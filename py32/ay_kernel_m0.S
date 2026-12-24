/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
    .syntax unified
    .cpu cortex-m0plus
    .thumb
/* Parallel 17-bit LFSR shift by r5 (0..15). r6 = &c->rng, r2 = 1. Result in r3. */
.macro ay_lfsr_shift
    ldr     r3, [r6, #0]
    lsrs    r4, r3, #2
    eors    r4, r3
    lsls    r2, r5
    subs    r2, #1
    ands    r4, r2
    lsrs    r3, r5
    movs    r2, #17
    subs    r2, r2, r5
    lsls    r4, r2
    orrs    r3, r4
    str     r3, [r6, #0]
.endm

/* Single 17-bit LFSR tick on r5 using scratch register tmp. */
.macro ay_lfsr_tick tmp
    lsrs    \tmp, r5, #2
    eors    \tmp, r5
    lsls    \tmp, \tmp, #31
    lsrs    \tmp, \tmp, #15
    lsrs    r5, r5, #1
    orrs    r5, \tmp
.endm

    .section .ramfunc.ay_chip_step_m0, "ax", %progbits
    .align 2
    .global ay_chip_step_m0
    .type ay_chip_step_m0, %function
    .thumb_func
/* uint32_t ay_chip_step_m0(ay8930_chip_t *chip, uint32_t ticks)
 * Advance noise, envelopes, and tones, then return packed [R:16|L:16]. */
ay_chip_step_m0:
    push    {r4-r7, lr}
    mov     r4, r8
    push    {r4}

    movs    r6, r0
    adds    r6, #72             /* r6 = &c->rng (regs[6]=+10, [7]=+11, [25]=+29, [26]=+30) */
    movs    r7, r6
    adds    r7, #36             /* r7 = &c->noise_cnt (mode=+3, out=+5, val=+6, pre=+7) */
    ldrb    r3, [r7, #3]        /* c->mode */
    movs    r4, #14
    ands    r3, r4
    cmp     r3, #10
    beq     .Lnoise_exp

    /* Compatibility-mode noise (5-bit period, LFSR clocked every 2nd tick). */
    ldrb    r2, [r6, #10]       /* c->regs[6] */
    movs    r4, #31
    ands    r2, r4
    bne     1f
    movs    r2, #1
1:
    ldrh    r3, [r7, #0]        /* c->noise_cnt */
    adds    r3, r3, r1          /* ncnt = noise_cnt + ticks */
    cmp     r2, #1
    bne     .Lnc_slow
    cmp     r3, #15
    bhi     .Lnc_slow
    ldrb    r4, [r7, #7]        /* noise_pre */
    adds    r5, r3, r4          /* ncnt + noise_pre */
    lsrs    r5, r5, #1          /* shifts */
    eors    r4, r3
    movs    r2, #1
    ands    r4, r2
    strb    r4, [r7, #7]
    ay_lfsr_shift
    movs    r2, #0
    strh    r2, [r7, #0]
    b       .Lnc_done

.Lnc_slow:
    cmp     r3, r2
    blo     .Lnc_store
    mov     ip, r1
    ldrb    r4, [r7, #7]
    ldr     r5, [r6, #0]
.Lnc_loop:
    subs    r3, r3, r2
    movs    r1, #1
    eors    r4, r1
    bne     .Lnc_next
    ay_lfsr_tick r1
.Lnc_next:
    cmp     r3, r2
    bhs     .Lnc_loop
    strb    r4, [r7, #7]
    str     r5, [r6, #0]
    mov     r1, ip
.Lnc_store:
    strh    r3, [r7, #0]
    ldr     r3, [r6, #0]
.Lnc_done:
    lsls    r3, r3, #31
    ldrb    r2, [r6, #11]       /* c->regs[7] */
    bpl     1f
    movs    r3, #0x38
    orrs    r2, r3
1:
    movs    r3, #0              /* expanded = 0 */
    b       .Lmix_start

    /* Expanded-mode noise (8-bit period, AND/OR threshold masks). */
.Lnoise_exp:
    ldrb    r2, [r6, #10]       /* c->regs[6] */
    cmp     r2, #0
    bne     1f
    movs    r2, #1
1:
    ldrh    r3, [r7, #0]        /* c->noise_cnt */
    adds    r3, r3, r1          /* ncnt */
    cmp     r2, #1
    bne     .Lne_slow
    cmp     r3, #15
    bhi     .Lne_slow
    ldrb    r4, [r6, #29]       /* regs[25] */
    ldrb    r5, [r6, #30]       /* regs[26] */
    orrs    r4, r5
    cmp     r4, #1
    bhi     .Lne_slow
    movs    r5, r3              /* shifts = ncnt */
    movs    r2, #1
    ands    r3, r2              /* ncnt & 1 */
    ldrb    r4, [r7, #7]
    eors    r4, r3
    strb    r4, [r7, #7]        /* noise_pre ^= ncnt & 1 */
    ldrb    r4, [r7, #5]
    eors    r4, r3
    strb    r4, [r7, #5]        /* noise_out ^= ncnt & 1 */
    movs    r4, #0
    strb    r4, [r7, #6]        /* noise_val = 0 */
    strh    r4, [r7, #0]        /* noise_cnt = 0 */
    ay_lfsr_shift
    b       .Lne_done

.Lne_slow:
    cmp     r3, r2
    blo     .Lne_store
    mov     r8, r0
    mov     ip, r1
    ldr     r5, [r6, #0]
    ldrb    r4, [r7, #6]
.Lne_loop:
    subs    r3, r3, r2
    ldrb    r0, [r7, #7]
    movs    r1, #1
    eors    r0, r1
    strb    r0, [r7, #7]
    ldrb    r0, [r6, #29]
    ands    r0, r5
    ldrb    r1, [r6, #30]
    orrs    r0, r1
    adds    r4, #1
    uxtb    r4, r4
    cmp     r4, r0
    blo     .Lne_next
    movs    r4, #0
    ldrb    r0, [r7, #5]
    movs    r1, #1
    eors    r0, r1
    strb    r0, [r7, #5]
    ay_lfsr_tick r0
.Lne_next:
    cmp     r3, r2
    bhs     .Lne_loop
    str     r5, [r6, #0]
    strb    r4, [r7, #6]
    mov     r0, r8
    mov     r1, ip
.Lne_store:
    strh    r3, [r7, #0]
.Lne_done:
    ldrb    r3, [r7, #5]        /* noise_out */
    ldrb    r2, [r6, #11]       /* c->regs[7] */
    cmp     r3, #0
    beq     1f
    movs    r3, #0x38
    orrs    r2, r3
1:
    movs    r3, #1              /* expanded = 1 */

.Lmix_start:
    /* r0 = chip, r1 = ticks, r2 = mixer, r3 = expanded.
     * r8 points to env[0], immediately after the three tone records. */
    movs    r7, r0
    adds    r7, #36
    mov     r8, r7
    movs    r4, #12
    cmp     r3, #0
    beq     .Lenv_end
    movs    r4, #36
.Lenv_end:
    adds    r4, r4, r7
    mov     ip, r4

.Lenv:
    ldrb    r3, [r7, #11]
    cmp     r3, #0
    bne     .Lnext_env
    ldr     r3, [r7]
    ldrh    r4, [r7, #4]
    adds    r3, r3, r1
    cmp     r3, r4
    blo     .Lstore_count
    cmp     r4, #1
    bhi     .Lenv_div
    movs    r5, r3
    movs    r3, #0
    b       .Lstep
.Lenv_div:
    cmp     r3, #255
    bhi     .Lenv_large
    cmp     r4, #112
    bhi     .Lenv_large
    ldr     r6, =k_ay_recip
    lsls    r5, r4, #1
    ldrh    r5, [r6, r5]
    adds    r5, #1
    muls    r5, r3
    lsrs    r5, r5, #16
    muls    r4, r5
    subs    r3, r3, r4
    b       .Lstep
.Lenv_large:
    bl      .Llarge
.Lstep:
    ldrb    r4, [r7, #6]
    ldrb    r6, [r7, #10]
    subs    r4, r4, r5
    bcs     .Lvolume
    ldrb    r5, [r7, #8]
    cmp     r5, #0
    beq     .Lwrap
    strb    r5, [r7, #11]
    movs    r3, #0
    movs    r4, #32
.Lwrap:
    /* Bit 5 counts the parity of crossed 32-step envelopes. */
    lsls    r5, r4, #26
    bpl     .Lmask
    ldrb    r5, [r7, #9]
    cmp     r5, #0
    beq     .Lmask
    movs    r5, #31
    eors    r6, r5
    strb    r6, [r7, #10]
.Lmask:
    movs    r5, #31
    ands    r4, r5
.Lvolume:
    strb    r4, [r7, #6]
    eors    r4, r6
    strb    r4, [r7, #7]
.Lstore_count:
    str     r3, [r7]
.Lnext_env:
    adds    r7, #12
    cmp     r7, ip
    bne     .Lenv

    /* One envelope means compatibility mode. Expanded tones run at 16x. */
    mov     r3, r8
    adds    r3, #12
    cmp     r3, r7
    beq     .Ltones
    lsls    r1, r1, #4
.Ltones:
    adds    r3, #76             /* env[1] to mix[0] */
    mov     ip, r3
    movs    r7, #0

.Ltone:
    ldr     r3, [r0]
    ldrh    r4, [r0, #4]
    adds    r3, r3, r1
    cmp     r3, r4
    blo     .Lsteady
    cmp     r4, #1
    bls     .Lunit
    cmp     r3, #255
    bhi     .Lslow
    ldrh    r5, [r0, #10]
    cmp     r5, #0
    beq     .Lslow
    muls    r5, r3
    lsrs    r5, r5, #16
    muls    r4, r5
    subs    r3, r3, r4
.Lphase:
    str     r3, [r0]
    ldrb    r3, [r0, #6]
    subs    r3, r3, r5
    movs    r4, #31
    ands    r3, r4
    strb    r3, [r0, #6]
    mov     r4, ip
    ldr     r4, [r4, #12]
    lsrs    r4, r3
    movs    r3, #1
    ands    r3, r4
    strb    r3, [r0, #7]
.Lgate:
    orrs    r3, r2
    movs    r4, #9
    ands    r3, r4
    cmp     r3, #9
    bne     .Lnext
    mov     r4, ip
    ldr     r3, [r4]
    lsls    r4, r3, #1
    bcc     .Lsum
    lsrs    r4, r4, #1          /* Remove the envelope flag from packed pan. */
    cmp     r1, #16
    blo     .Lcompat
    movs    r5, #43
    ldrb    r3, [r0, r5]
    ldr     r5, =k_ay_vol32
.Lamp:
    lsls    r3, r3, #1
    ldrh    r3, [r5, r3]
    muls    r3, r4
    lsrs    r3, r3, #3
    ldr     r5, =0x1fff1fff
    ands    r3, r5
.Lsum:
    adds    r7, r7, r3
.Lnext:
    adds    r0, #12
    movs    r3, #4
    add     ip, r3
    lsrs    r2, r2, #1
    cmp     r0, r8
    bne     .Ltone
    movs    r0, r7
    pop     {r4}
    mov     r8, r4
    pop     {r4-r7, pc}

.Lsteady:
    str     r3, [r0]
    ldrb    r3, [r0, #7]
    b       .Lgate
.Lcompat:
    mov     r5, r8
    ldrb    r3, [r5, #7]
    lsrs    r3, r3, #1
    ldr     r5, =k_ay_vol16
    b       .Lamp
.Lunit:
    movs    r5, r3
    movs    r3, #0
    b       .Lphase

.Lslow:
    bl      .Llarge
    b       .Lphase
.Llarge:
    subs    r3, r3, r4
    movs    r5, #1
    cmp     r3, r4
    bhs     .Lreduce
    bx      lr
.Lreduce:
    /* A period reduction can leave a large count from the previous period. */
    push    {r0-r2, lr}
    mov     r6, ip
    movs    r0, r3
    movs    r1, r4
    bl      __aeabi_uidivmod
    adds    r5, r0, #1
    movs    r3, r1
    mov     ip, r6
    pop     {r0-r2, pc}
    .size ay_chip_step_m0, .-ay_chip_step_m0
