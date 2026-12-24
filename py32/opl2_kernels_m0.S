/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/*
 * Hand-tuned ARMv6-M (Cortex-M0+) Thumb-1 OPL2 (YM3812) kernels in 0-WS .ramfunc SRAM.
 *
 * Renders 16 samples per block (OPL2F_BLOCK_SAMPLES = 16):
 *   opl2_fm_ch16_m0(args, mix, exprom_inv)
 *   opl2_op_add16_m0(args, mix, exprom_inv)
 *
 * Uses branchless log-sine + ~exprom evaluation:
 *   env < 0x0C00 and logsin <= 0x859, so wf + env never carries into bit 15 (sign).
 *   lsls #17 moves bit 15 into Carry (sbcs gives 0 if neg, -1 if pos) and aligns bits 14..8.
 *   asrs on ~exprom preserves exact 1's-complement magnitude.
 */

    .syntax unified
    .cpu cortex-m0plus
    .thumb

/* Struct offsets (verified via _Static_assert in opl2_fast.c):
 *   args: +0=mod, +4=car, +8=env_pack ((env_c<<16)|env_m), +12=inc_m, +16=inc_c, +20=fb_sh
 *   op  : +0=wf_ptr, +4=phase, +34=out (int16), +36=prout (int16)
 */

/* Branchless log-sine + ~exprom evaluation.
 * Input: r3 = logsin + env_sh3 (bit 15 = sign, env < 0x0C00), r7 = k_exprom_inv.
 * Output: r0 = signed 1's-complement operator sample. Clobbers r2 and r3.
 */
.macro eval_exp_r3
    uxtb    r0, r3
    lsls    r0, r0, #1
    ldrsh   r0, [r7, r0]
    lsls    r3, r3, #17
    sbcs    r2, r2
    lsrs    r3, r3, #25
    asrs    r0, r3
    eors    r0, r2
.endm

    .section .ramfunc.opl2_fm_ch16_m0, "ax", %progbits
    .align 2
    .global opl2_fm_ch16_m0
    .type opl2_fm_ch16_m0, %function

opl2_fm_ch16_m0:
    push    {r4, r5, r6, r7, lr}
    mov     r4, r8
    mov     r5, r9
    mov     r6, r10
    mov     r7, r11
    push    {r4, r5, r6, r7}
    /* Local stack frame (8 bytes): [sp,#0]=args, [sp,#4]=fb_sh */
    sub     sp, #8
    str     r0, [sp, #0]

    movs    r7, r2              /* r7 = k_exprom_inv (0-WS SRAM) */
    ldr     r2, [r0, #8]        /* env_pack = (env_c<<16) | env_m */
    mov     r12, r2
    ldr     r3, [r0, #12]       /* inc_m */
    mov     r10, r3
    ldr     r3, [r0, #16]       /* inc_c */
    mov     r11, r3

    /* mix_end = mix + 64 (16 x int32) in lr. */
    movs    r3, #64
    adds    r3, r1, r3
    mov     lr, r3

    ldr     r6, [r0, #0]        /* mod */
    ldr     r3, [r0, #4]        /* car */
    ldr     r4, [r6, #4]        /* ph_m */
    ldr     r5, [r3, #4]        /* ph_c */
    ldr     r2, [r6, #0]        /* mod->wf_ptr */
    mov     r8, r2
    ldr     r2, [r3, #0]        /* car->wf_ptr */
    mov     r9, r2

    /* Muted modulator fast path (env_m >= 0x0C00). */
    mov     r2, r12
    uxth    r2, r2
    movs    r3, #0xC0
    lsls    r3, r3, #4
    cmp     r2, r3
    blo     1f
    b       .Lcar_only
1:

    /* Check feedback shift: 0 = no feedback, else fb_sh in 2..8. */
    ldr     r3, [r0, #20]
    cmp     r3, #0
    bne     .Lfm_fb_setup

/* One 2-op FM sample without feedback. r6 = env_m, r12 = env_c. */
.macro fm_nofb_sample
    lsrs    r3, r4, #9
    lsls    r3, r3, #22
    lsrs    r3, r3, #21
    mov     r2, r8
    ldrh    r3, [r2, r3]
    adds    r3, r3, r6
    eval_exp_r3
    add     r4, r10

    lsrs    r3, r5, #9
    adds    r3, r3, r0
    lsls    r3, r3, #22
    lsrs    r3, r3, #21
    mov     r2, r9
    ldrh    r3, [r2, r3]
    mov     r0, r12
    adds    r3, r3, r0
    eval_exp_r3
    add     r5, r11

    ldr     r3, [r1, #0]
    adds    r3, r3, r0
    stmia   r1!, {r3}
.endm

/* -------- Path 1: 2-op FM, no feedback (unrolled 2x, r6=env_m, r12=env_c) -------- */
    movs    r6, r2              /* r6 = env_m (0..0xBFF) */
    mov     r0, r12
    lsrs    r0, r0, #16
    mov     r12, r0             /* r12 = env_c (0..0xBFF) */
.Lfm_nofb_loop:
    fm_nofb_sample
    fm_nofb_sample
    cmp     r1, lr
    bne     .Lfm_nofb_loop
    b       .Lstore_phases

/* -------- Path 2: 2-op FM with feedback (prout:out packed in r6) -------- */
.Lfm_fb_setup:
    str     r3, [sp, #4]
    movs    r2, #34
    ldrh    r0, [r6, r2]        /* out */
    movs    r2, #36
    ldrh    r3, [r6, r2]        /* prout */
    lsls    r3, r3, #16
    movs    r6, r3
    orrs    r6, r0

.Lfm_fb_loop:
    sxth    r0, r6              /* o0 */
    asrs    r2, r6, #16         /* o1 */
    adds    r0, r0, r2
    ldr     r3, [sp, #4]        /* fb_sh */
    asrs    r0, r3              /* fbmod */
    lsrs    r3, r4, #9
    adds    r3, r3, r0
    lsls    r3, r3, #22
    lsrs    r3, r3, #21
    mov     r2, r8
    ldrh    r3, [r2, r3]
    mov     r0, r12
    uxth    r0, r0
    adds    r3, r3, r0
    eval_exp_r3
    add     r4, r10

    lsls    r6, r6, #16
    uxth    r2, r0
    orrs    r6, r2

    lsrs    r3, r5, #9
    adds    r3, r3, r0
    lsls    r3, r3, #22
    lsrs    r3, r3, #21
    mov     r2, r9
    ldrh    r3, [r2, r3]
    mov     r0, r12
    lsrs    r0, r0, #16
    adds    r3, r3, r0
    eval_exp_r3
    add     r5, r11

    ldr     r3, [r1, #0]
    adds    r3, r3, r0
    stmia   r1!, {r3}

    cmp     r1, lr
    bne     .Lfm_fb_loop

    ldr     r0, [sp, #0]
    ldr     r2, [r0, #0]
    strh    r6, [r2, #34]
    lsrs    r6, r6, #16
    strh    r6, [r2, #36]
    b       .Lstore_phases

/* -------- Path 3: Modulator muted -> carrier-only loop -------- */
.Lcar_only:
    mov     r3, r10
    lsls    r3, r3, #4          /* inc_m * 16 */
    adds    r4, r4, r3
    mov     r6, r12
    lsrs    r6, r6, #16         /* env_c */

.Lcar_only_loop:
    lsrs    r3, r5, #9
    lsls    r3, r3, #22
    lsrs    r3, r3, #21
    mov     r2, r9
    ldrh    r3, [r2, r3]
    adds    r3, r3, r6
    eval_exp_r3
    add     r5, r11

    ldr     r3, [r1, #0]
    adds    r3, r3, r0
    stmia   r1!, {r3}

    cmp     r1, lr
    bne     .Lcar_only_loop

.Lstore_phases:
    ldr     r0, [sp, #0]
    ldr     r2, [r0, #0]
    ldr     r3, [r0, #4]
    str     r4, [r2, #4]
    str     r5, [r3, #4]

    add     sp, #8
    pop     {r4, r5, r6, r7}
    mov     r8, r4
    mov     r9, r5
    mov     r10, r6
    mov     r11, r7
    pop     {r4, r5, r6, r7, pc}

    .size opl2_fm_ch16_m0, . - opl2_fm_ch16_m0


/*
 * Additive single-operator 16-sample kernel in 0-WS .ramfunc SRAM.
 * Call: opl2_op_add16_m0(args, mix, exprom_inv).
 * Offsets in args: +0=op, +4=env_sh3, +8=inc, +12=fb_sh.
 */
    .section .ramfunc.opl2_op_add16_m0, "ax", %progbits
    .align 2
    .global opl2_op_add16_m0
    .type opl2_op_add16_m0, %function

opl2_op_add16_m0:
    push    {r4, r5, r6, r7, lr}
    mov     r4, r8
    mov     r5, r9
    mov     r6, r10
    push    {r4, r5, r6}

    movs    r7, r2              /* k_exprom_inv */
    ldr     r4, [r0, #0]        /* op */
    mov     r12, r4             /* save op ptr in r12 */
    ldr     r5, [r0, #4]        /* env_sh3 */
    ldr     r3, [r0, #8]        /* inc */
    mov     r10, r3
    ldr     r2, [r4, #0]        /* op->wf_ptr */
    mov     r8, r2
    ldr     r6, [r0, #12]       /* fb_sh */
    ldr     r4, [r4, #4]        /* phase */

    movs    r3, #64
    adds    r3, r1, r3
    mov     lr, r3              /* mix_end */

    cmp     r6, #0
    bne     .Ladd_fb_setup

.Ladd_nofb_loop:
    lsrs    r3, r4, #9
    lsls    r3, r3, #22
    lsrs    r3, r3, #21
    mov     r2, r8
    ldrh    r3, [r2, r3]
    adds    r3, r3, r5
    eval_exp_r3
    add     r4, r10

    ldr     r3, [r1, #0]
    adds    r3, r3, r0
    stmia   r1!, {r3}
    cmp     r1, lr
    bne     .Ladd_nofb_loop
    b       .Ladd_done

.Ladd_fb_setup:
    mov     r9, r6              /* r9 = fb_sh */
    mov     r2, r12             /* op */
    movs    r3, #34
    ldrh    r0, [r2, r3]        /* out */
    movs    r3, #36
    ldrh    r3, [r2, r3]        /* prout */
    lsls    r3, r3, #16
    movs    r6, r3
    orrs    r6, r0

.Ladd_fb_loop:
    sxth    r0, r6
    asrs    r2, r6, #16
    adds    r0, r0, r2
    mov     r3, r9
    asrs    r0, r3
    lsrs    r3, r4, #9
    adds    r3, r3, r0
    lsls    r3, r3, #22
    lsrs    r3, r3, #21
    mov     r2, r8
    ldrh    r3, [r2, r3]
    adds    r3, r3, r5
    eval_exp_r3
    add     r4, r10

    lsls    r6, r6, #16
    uxth    r2, r0
    orrs    r6, r2

    ldr     r3, [r1, #0]
    adds    r3, r3, r0
    stmia   r1!, {r3}
    cmp     r1, lr
    bne     .Ladd_fb_loop

    mov     r2, r12
    strh    r6, [r2, #34]
    lsrs    r6, r6, #16
    strh    r6, [r2, #36]

.Ladd_done:
    mov     r2, r12
    str     r4, [r2, #4]

    pop     {r4, r5, r6}
    mov     r8, r4
    mov     r9, r5
    mov     r10, r6
    pop     {r4, r5, r6, r7, pc}

    .size opl2_op_add16_m0, . - opl2_op_add16_m0
