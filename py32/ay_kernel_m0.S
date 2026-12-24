/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
    .syntax unified
    .cpu cortex-m0plus
    .thumb
    .section .ramfunc.ay_mix_m0, "ax", %progbits
    .align 2
    .global ay_mix_m0
    .type ay_mix_m0, %function
    .thumb_func
/* r0 = chip, r1 = ticks, r2 = mixer, r3 = expanded.
 * r8 points to env[0], immediately after the three tone records. */
ay_mix_m0:
    push    {r4-r7, lr}
    mov     r4, r8
    push    {r4}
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
    .size ay_mix_m0, .-ay_mix_m0
