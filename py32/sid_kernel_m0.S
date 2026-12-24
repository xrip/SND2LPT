/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/*
 * Thumb-1 .ramfunc 2x-oversampled nonlinear MOS 6581 SVF filter kernel for Cortex-M0+.
 *
 * int32_t sid_filter_2x_m0(sid_filter_t *flt, int32_t in, uint32_t mode)
 *   r0 = flt  ([0]=lp, [4]=bp, [8]=f_q14 (u16), [10]=damp_q12 (u16))
 *   r1 = in
 *   r2 = mode (bit 4=LP, bit 5=BP, bit 6=HP)
 */
    .syntax unified
    .cpu cortex-m0plus
    .thumb

    .section .ramfunc, "ax", %progbits
    .align 2
    .global sid_filter_2x_m0
    .thumb_func
sid_filter_2x_m0:
    push    {r4-r7, lr}
    mov     r12, r0             /* save flt pointer */
    ldr     r4, [r0, #0]        /* r4 = lp */
    ldr     r5, [r0, #4]        /* r5 = bp */
    ldrh    r6, [r0, #8]        /* r6 = f_q14 */
    ldrh    r7, [r0, #10]       /* r7 = damp_q12 */

    /* Soft-clip threshold constant: 12288 = 3 << 12 */
    movs    r3, #3
    lsls    r3, r3, #12         /* r3 = 12288 */
    mov     lr, r3              /* lr = 12288 */

    /* ---- Pass 1 (64 kHz) ---- */
    movs    r0, r5
    muls    r0, r7              /* bp * damp_q12 */
    asrs    r0, r0, #12
    subs    r3, r1, r4          /* in - lp */
    subs    r3, r3, r0          /* r3 = hp */

    movs    r0, r3
    muls    r0, r6              /* hp * f_q14 */
    asrs    r0, r0, #14
    adds    r5, r5, r0          /* bp += (hp * f) >> 14 */

    mov     r0, lr              /* r0 = +12288 */
    cmp     r5, r0
    ble     1f
    subs    r5, r5, r0
    asrs    r5, r5, #2
    adds    r5, r5, r0
    b       2f
1:
    negs    r0, r0              /* r0 = -12288 */
    cmp     r5, r0
    bge     2f
    subs    r5, r5, r0
    asrs    r5, r5, #2
    adds    r5, r5, r0
2:
    movs    r0, r5
    muls    r0, r6              /* bp * f_q14 */
    asrs    r0, r0, #14
    adds    r4, r4, r0          /* lp += (bp * f) >> 14 */

    /* ---- Pass 2 (64 kHz) ---- */
    movs    r0, r5
    muls    r0, r7
    asrs    r0, r0, #12
    subs    r3, r1, r4
    subs    r3, r3, r0          /* r3 = hp (final) */

    movs    r0, r3
    muls    r0, r6
    asrs    r0, r0, #14
    adds    r5, r5, r0

    mov     r0, lr              /* r0 = +12288 */
    cmp     r5, r0
    ble     3f
    subs    r5, r5, r0
    asrs    r5, r5, #2
    adds    r5, r5, r0
    b       4f
3:
    negs    r0, r0              /* r0 = -12288 */
    cmp     r5, r0
    bge     4f
    subs    r5, r5, r0
    asrs    r5, r5, #2
    adds    r5, r5, r0
4:
    movs    r0, r5
    muls    r0, r6
    asrs    r0, r0, #14
    adds    r4, r4, r0          /* r4 = lp (final), r5 = bp (final) */

    /* Store updated lp and bp */
    mov     r1, r12
    str     r4, [r1, #0]
    str     r5, [r1, #4]

    /* Mix selected outputs: mode bit 4=LP, bit 5=BP, bit 6=HP */
    movs    r0, #0
    lsls    r2, r2, #25         /* bit 6 -> bit 31 (N), bit 5 -> bit 30, bit 4 -> bit 29 */
    bpl     5f
    adds    r0, r0, r3          /* + HP */
5:
    lsls    r2, r2, #1          /* bit 5 -> bit 31 (N) */
    bpl     6f
    adds    r0, r0, r5          /* + BP */
6:
    lsls    r2, r2, #1          /* bit 4 -> bit 31 (N) */
    bpl     7f
    adds    r0, r0, r4          /* + LP */
7:
    pop     {r4-r7, pc}
    .size sid_filter_2x_m0, .-sid_filter_2x_m0
