/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
    .syntax unified
    .cpu cortex-m0plus
    .thumb

/* The wave index uses the old phase. Gain advances before the multiply.
 * ASRS rounds toward negative infinity before panning, as in the C mixer. */
.macro sample offset, stereo
    lsrs    r7, r4, #23
    lsls    r7, r7, #1
    ldrsh   r7, [r1, r7]
    adds    r4, r4, r5
    add     r6, ip
    muls    r7, r6
    asrs    r7, r7, #16
    ldr     r0, [r2, #\offset]
    adds    r0, r0, r7
    str     r0, [r2, #\offset]
.if \stereo
    mov     r0, lr
    muls    r7, r0
    asrs    r7, r7, #8
    ldr     r0, [r3, #\offset]
    adds    r0, r0, r7
    str     r0, [r3, #\offset]
.endif
.endm

.macro block stereo
1:
    sample  0, \stereo
    sample  4, \stereo
    sample  8, \stereo
    sample  12, \stereo
    adds    r2, #16
.if \stereo
    adds    r3, #16
.endif
    ldr     r0, [sp, #4]
    cmp     r2, r0
    bne     1b
.endm

    .section .ramfunc.midi_melodic16_m0, "ax", %progbits
    .align 2
    .global midi_melodic16_m0
    .type midi_melodic16_m0, %function
    .thumb_func
/* r0 = voice, r1 = wave, r2 = mono or left, r3 = NULL or right.
 * The pan law leaves one side at unity. Keep that accumulator in r2. */
midi_melodic16_m0:
    push    {r0, r2, r4-r7, lr}
    ldr     r4, [r0, #16]
    ldr     r5, [r0, #20]
    ldr     r6, [r0, #24]
    ldr     r7, [r0, #28]
    mov     ip, r7
    cmp     r3, #0
    beq     .Lmono
    ldrh    r7, [r0, #8]
    cmp     r7, #255
    bls     .Lswap
    ldrh    r7, [r0, #10]
    b       .Lpan
.Lswap:
    movs    r0, r2
    movs    r2, r3
    movs    r3, r0
.Lpan:
    mov     lr, r7
    movs    r0, r2
    adds    r0, #64
    str     r0, [sp, #4]
    block   1
    b       .Ldone
.Lmono:
    movs    r0, r2
    adds    r0, #64
    str     r0, [sp, #4]
    block   0
.Ldone:
    ldr     r0, [sp]
    str     r4, [r0, #16]
    str     r6, [r0, #24]
    add     sp, #8
    pop     {r4-r7, pc}
    .size midi_melodic16_m0, .-midi_melodic16_m0

    .align 2
    .global midi_find_m0
    .type midi_find_m0, %function
    .thumb_func
/* Search by little-endian [note:channel]. The shifted mask excludes stale keys. */
midi_find_m0:
    cmp     r1, #0
    beq     .Lmiss
.Lscan:
    ldrh    r3, [r0]
    cmp     r3, r2
    beq     .Lmatch
.Lskip:
    adds    r0, #32
    lsrs    r1, r1, #1
    bne     .Lscan
.Lmiss:
    movs    r0, #0
    bx      lr
.Lmatch:
    lsls    r3, r1, #31
    beq     .Lskip
    bx      lr
    .size midi_find_m0, .-midi_find_m0

/* A matching key wins immediately. Otherwise keep the smallest unsigned rank. */
.macro candidate reg
    uxth    r7, \reg
    cmp     r7, r1
    beq     .Lhit_\reg
    cmp     \reg, r2
    bhs     1f
    movs    r2, \reg
1:
.endm

    .align 2
    .global midi_choose_m0
    .type midi_choose_m0, %function
    .thumb_func
midi_choose_m0:
    push    {r4-r7, lr}
    movs    r2, r0
    adds    r2, #96
    mov     ip, r2
    movs    r2, #0
    mvns    r2, r2
.Lrank:
    ldmia   r0!, {r3-r6}
    candidate r3
    candidate r4
    candidate r5
    candidate r6
    cmp     r0, ip
    bne     .Lrank
    b       .Lslot
.Lhit_r3:
    movs    r2, r3
    b       .Lslot
.Lhit_r4:
    movs    r2, r4
    b       .Lslot
.Lhit_r5:
    movs    r2, r5
    b       .Lslot
.Lhit_r6:
    movs    r2, r6
.Lslot:
    lsls    r0, r2, #11
    lsrs    r0, r0, #27
    pop     {r4-r7, pc}
    .size midi_choose_m0, .-midi_choose_m0
