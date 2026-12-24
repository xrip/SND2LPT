/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
    .syntax unified
    .cpu cortex-m0plus
    .thumb

/* r4 walks 16-byte voice records. r3 holds twice the current noise bit.
 * Both stereo lanes fit in the packed sum, even with all 12 voices on. */
.macro voice
    ldmia   r4!, {r0-r2}
    adds    r2, r2, r1
    subs    r4, #4
    str     r2, [r4]
    lsrs    r2, r2, #31
    lsls    r2, r2, #2
    orrs    r2, r3
    ldrb    r1, [r4, #7]
    lsrs    r1, r2
    lsls    r1, r1, #30
    lsrs    r1, r1, #30
    muls    r0, r1
    adds    r7, r7, r0
    adds    r4, #8
.endm

    .section .ramfunc.cms_synth_sample, "ax", %progbits
    .align 2
    .global cms_synth_sample
    .type cms_synth_sample, %function
    .thumb_func
cms_synth_sample:
    push    {r0-r2, r4-r7, lr}
    adds    r0, #4
    movs    r7, #0
.Lchip:
    mov     ip, r0
    ldrh    r1, [r0]
    cmp     r1, #1              /* enable = 1 and sync = 0 */
    bne     .Lnext_chip
    adds    r4, r0, #4
    movs    r5, r0
    adds    r5, #100
    movs    r6, r5
    adds    r6, #32
.Lgroup:
    ldr     r3, [r5, #12]
    lsls    r3, r3, #31
    lsrs    r3, r3, #30
    voice
    voice
    /* An envelope tick affects the third voice in the current sample. */
    ldrb    r0, [r6, #4]
    movs    r1, #0xa0
    ands    r0, r1
    cmp     r0, #0x80
    bne     .Lthird
    movs    r1, r4
    subs    r1, #12
    ldr     r1, [r1]
    lsls    r1, r1, #1
    ldr     r0, [r6]
    adds    r0, r0, r1
    str     r0, [r6]
    bcc     .Lthird
    ldrb    r0, [r6, #5]
    cmp     r0, #32
    bhs     .Lthird
    ldrb    r1, [r6, #4]
    lsls    r2, r1, #28         /* Carry = 3-bit mode. Advance by 1 + carry. */
    movs    r2, #1
    adcs    r0, r2
    cmp     r0, #32
    blo     .Llookup
    lsls    r2, r1, #30
    bmi     .Lrepeat
    movs    r0, #32
    strb    r0, [r6, #5]
    movs    r0, #0
    b       .Llevels
.Lrepeat:
    subs    r0, #32
.Llookup:
    strb    r0, [r6, #5]
    movs    r2, #14
    ands    r2, r1
    lsls    r2, r2, #4          /* 32 entries for each of the eight shapes. */
    adds    r2, r2, r0
    ldr     r0, =k_saa_env
    ldrb    r0, [r0, r2]
.Llevels:
    mov     lr, r3
    movs    r2, #15
    lsls    r3, r1, #27
    bpl     .Lmask
    subs    r2, #1
.Lmask:
    ands    r0, r2
    movs    r3, r0
    lsls    r1, r1, #31
    beq     .Lscale
    eors    r0, r2              /* Invert the right envelope when bit 0 is set. */
.Lscale:
    ldrb    r1, [r6, #6]
    movs    r2, #14
    ands    r2, r1
    muls    r3, r2
    lsls    r3, r3, #3
    movs    r2, #14
    lsrs    r1, r1, #4
    ands    r1, r2
    muls    r0, r1
    lsls    r0, r0, #19
    orrs    r0, r3
    str     r0, [r4]
    mov     r3, lr
.Lthird:
    voice
    ldr     r0, [r5, #8]
    ldr     r1, [r5, #4]
    adds    r0, r0, r1
    str     r0, [r5, #8]
    bcc     .Lnext_group
    ldr     r0, [r5, #12]
    lsrs    r1, r0, #17
    lsrs    r2, r0, #10
    eors    r1, r2
    lsrs    r1, r1, #1
    adcs    r0, r0
    str     r0, [r5, #12]
.Lnext_group:
    adds    r5, #16
    adds    r6, #8
    mov     r0, ip
    adds    r0, #100
    cmp     r4, r0
    bne     .Lgroup
.Lnext_chip:
    mov     r0, ip
    ldr     r3, [sp]
    adds    r3, #4
    cmp     r0, r3
    bne     .Ldone
    adds    r0, #148
    b       .Lchip
.Ldone:
    movs    r0, #90
    lsls    r0, r0, #8
    subs    r1, r7, r0
    lsrs    r2, r7, #16
    subs    r2, r2, r0
    ldr     r3, [sp, #4]
    strh    r1, [r3]
    ldr     r3, [sp, #8]
    strh    r2, [r3]
    add     sp, #12
    pop     {r4-r7, pc}
    .size cms_synth_sample, .-cms_synth_sample
