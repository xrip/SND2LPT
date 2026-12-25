/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/*
 * Hand-tuned RV32EC 0-WS .ramfunc OPL2 (YM3812) 16-sample FM kernel for CH32V003.
 * Call: opl2_fm_ch16_rv32(args, mix, k_logsin_q, k_exprom_inv)
 *
 * Struct offsets (verified via _Static_assert in opl2_fast.c):
 *   args: +0=mod, +4=car, +8=env_pack ((env_c<<16)|env_m), +12=inc_m, +16=inc_c, +20=fb_sh
 *   op  : +0=phase, +26=out (int16), +28=prout (int16), +42=wf (uint8)
 */

    .section .ramfunc.opl2_fm_ch16_rv32, "ax", @progbits
    .align 2
    .global opl2_fm_ch16_rv32
    .type opl2_fm_ch16_rv32, @function

opl2_fm_ch16_rv32:
    addi    sp, sp, -48
    sw      ra, 44(sp)
    sw      s0, 40(sp)
    sw      s1, 36(sp)
    sw      tp, 32(sp)
    sw      a0, 0(sp)           /* args */

    /* Load pointers, phases, waveforms, and increments. */
    lw      t0, 0(a0)           /* mod */
    lw      t1, 4(a0)           /* car */
    lw      a4, 0(t0)           /* ph_m */
    lw      a5, 0(t1)           /* ph_c */
    lbu     t2, 42(t0)          /* wf_m */
    sw      t2, 4(sp)
    lbu     t2, 42(t1)          /* wf_c */
    sw      t2, 8(sp)
    lw      t2, 8(a0)           /* env_pack */
    sw      t2, 12(sp)
    lw      s0, 12(a0)          /* inc_m */
    lw      s1, 16(a0)          /* inc_c */
    addi    tp, a1, 64          /* mix_end = mix + 16 * 4 */

    /* Check muted modulator fast path (env_m >= 0xC00). */
    slli    t1, t2, 16
    srli    t1, t1, 16          /* env_m */
    li      t2, 0xC00
    bgeu    t1, t2, .Lcar_only

    /* Check feedback shift: 0 = no feedback, else fb_sh in 2..8. */
    lw      t2, 20(a0)          /* fb_sh */
    bnez    t2, .Lfm_fb_setup

/* -------- Path 1: 2-op FM, no feedback -------- */
.Lfm_nofb_loop:
    srli    t0, a4, 9
    lhu     t1, 12(sp)          /* env_m */
    lw      a0, 4(sp)           /* wf_m */
    jal     ra, .Leval_op
    add     a4, a4, s0          /* ph_m += inc_m */

    srli    t2, a5, 9
    add     t0, t2, t0          /* (ph_c >> 9) + mod_out */
    lhu     t1, 14(sp)          /* env_c */
    lw      a0, 8(sp)           /* wf_c */
    jal     ra, .Leval_op
    add     a5, a5, s1          /* ph_c += inc_c */

    lw      t1, 0(a1)
    add     t1, t1, t0
    sw      t1, 0(a1)
    addi    a1, a1, 4
    bne     a1, tp, .Lfm_nofb_loop
    j       .Lstore_phases

/* -------- Path 2: 2-op FM with feedback -------- */
.Lfm_fb_setup:
    sw      t2, 16(sp)          /* fb_sh */
    lh      t1, 26(t0)          /* mod->out */
    sw      t1, 20(sp)
    lh      t1, 28(t0)          /* mod->prout */
    sw      t1, 24(sp)

.Lfm_fb_loop:
    lw      t0, 20(sp)          /* o0 */
    lw      t1, 24(sp)          /* o1 */
    add     t0, t0, t1
    lw      t2, 16(sp)          /* fb_sh */
    sra     t0, t0, t2          /* (o0 + o1) >> fb_sh */
    srli    t1, a4, 9
    add     t0, t1, t0
    lhu     t1, 12(sp)          /* env_m */
    lw      a0, 4(sp)           /* wf_m */
    jal     ra, .Leval_op
    add     a4, a4, s0

    /* Shift feedback history: o1 = o0, o0 = m */
    lw      t1, 20(sp)
    sw      t1, 24(sp)
    sw      t0, 20(sp)

    srli    t2, a5, 9
    add     t0, t2, t0
    lhu     t1, 14(sp)          /* env_c */
    lw      a0, 8(sp)           /* wf_c */
    jal     ra, .Leval_op
    add     a5, a5, s1

    lw      t1, 0(a1)
    add     t1, t1, t0
    sw      t1, 0(a1)
    addi    a1, a1, 4
    bne     a1, tp, .Lfm_fb_loop

    lw      a0, 0(sp)
    lw      t0, 0(a0)           /* mod */
    lw      t1, 20(sp)
    sh      t1, 26(t0)          /* mod->out */
    lw      t1, 24(sp)
    sh      t1, 28(t0)          /* mod->prout */
    j       .Lstore_phases

/* -------- Path 3: Muted modulator (carrier only) -------- */
.Lcar_only:
    slli    t0, s0, 4           /* inc_m << 4 */
    add     a4, a4, t0

.Lcar_only_loop:
    srli    t0, a5, 9
    lhu     t1, 14(sp)          /* env_c */
    lw      a0, 8(sp)           /* wf_c */
    jal     ra, .Leval_op
    add     a5, a5, s1

    lw      t1, 0(a1)
    add     t1, t1, t0
    sw      t1, 0(a1)
    addi    a1, a1, 4
    bne     a1, tp, .Lcar_only_loop

.Lstore_phases:
    lw      a0, 0(sp)
    lw      t0, 0(a0)
    lw      t1, 4(a0)
    sw      a4, 0(t0)           /* mod->phase */
    sw      a5, 0(t1)           /* car->phase */

    lw      tp, 32(sp)
    lw      s1, 36(sp)
    lw      s0, 40(sp)
    lw      ra, 44(sp)
    addi    sp, sp, 48
    ret

/* Internal leaf helper: t0=phase_idx, t1=env_sh3, a0=wf, a2=k_logsin_q, a3=k_exprom_inv -> t0 */
.Leval_op:
    andi    t0, t0, 0x3FF
    beqz    a0, .Lwf0
    li      t2, 1
    beq     a0, t2, .Lwf1
    li      t2, 2
    beq     a0, t2, .Lwf2
    /* wf == 3: pulse-sine */
    andi    t2, t0, 0x100
    bnez    t2, .Lret_zero
    andi    t2, t0, 0xFF
    li      a0, 0
    j       .Llookup
.Lwf1:
    andi    t2, t0, 0x200
    bnez    t2, .Lret_zero
.Lwf2:
    slli    t2, t0, 23
    srai    t2, t2, 31
    xor     t2, t0, t2
    andi    t2, t2, 0xFF
    li      a0, 0
    j       .Llookup
.Lwf0:
    slli    t2, t0, 23
    srai    t2, t2, 31
    xor     t2, t0, t2
    andi    t2, t2, 0xFF
    slli    a0, t0, 22
    srai    a0, a0, 31
.Llookup:
    slli    t2, t2, 1
    add     t2, t2, a2
    lhu     t2, 0(t2)
    add     t1, t1, t2
    li      t2, 0xC00
    bgeu    t1, t2, .Lret_zero
    andi    t2, t1, 0xFF
    slli    t2, t2, 1
    add     t2, t2, a3
    lh      t0, 0(t2)
    srli    t1, t1, 8
    sra     t0, t0, t1
    not     a0, a0
    xor     t0, t0, a0
    ret
.Lret_zero:
    li      t0, 0
    ret

    .size opl2_fm_ch16_rv32, . - opl2_fm_ch16_rv32
