/* SPDX-License-Identifier: LGPL-2.1-or-later
 * SND2LPT LA32 port based on Munt. See NOTICE.md. */
    .syntax unified
    .cpu cortex-m0plus
    .thumb

.macro function name
    .section .time_critical.\name, "ax", %progbits
    .balign 4
    .global \name
    .type \name, %function
    .thumb_func
\name:
.endm

/* r2 is a signed packed log word. The packer already inverted the mantissa.
 * r5 includes the fixed PCM attenuation of 40 log units. */
.macro pcm_value
    asrs    r3, r2, #31
    lsls    r2, r2, #17
    lsrs    r2, r2, #16
    lsrs    r0, r5, #10
    adds    r2, r2, r0
    lsls    r0, r2, #20
    lsrs    r0, r0, #19
    ldrh    r0, [r7, r0]
    lsrs    r2, r2, #12
    lsrs    r0, r0, r2
    eors    r0, r3
    subs    r0, r0, r3
.endm

/* r4 = Q8 position, r5 = level, r6 = wave base, r7 = exponent table.
 * r8/r9 = steps, r10 = wave limit, r11 = output end, lr = source bytes. */
.macro pcm_loop interpolate
.Lpcm\@:
.if \interpolate
    /* The carry gives the sample parity. An even index and its neighbor
     * share one aligned flash word. */
    lsrs    r0, r4, #9
    bcs     .Lodd\@
    lsls    r0, r0, #2
    ldr     r2, [r6, r0]
    mov     ip, r2
    sxth    r2, r2
    pcm_value
    mov     r2, ip
    mov     ip, r0
    asrs    r2, r2, #16
    b       .Ldecode_second\@
.Lodd\@:
    lsls    r0, r0, #2
    adds    r0, #2
    mov     ip, r0
.else
    lsrs    r0, r4, #8
    lsls    r0, r0, #1
.endif
    ldrsh   r2, [r6, r0]
    pcm_value
.if \interpolate
    mov     r2, ip
    mov     ip, r0
    adds    r2, #2
    cmp     r2, lr
    bhs     .Llast\@
.Lsecond\@:
    ldrsh   r2, [r6, r2]
.Ldecode_second\@:
    pcm_value
.Lblend\@:
    mov     r2, ip
    subs    r0, r0, r2
    lsls    r3, r4, #24
    lsrs    r3, r3, #25
    muls    r0, r3
    asrs    r0, r0, #7
    adds    r0, r0, r2
.endif
    add     r4, r8
    cmp     r4, r10
    bhs     .Lwrap\@
.Lstore\@:
    strh    r0, [r1]
    adds    r1, #2
    add     r5, r9
    cmp     r1, r11
    blo     .Lpcm\@
    b       .Lpcm_done
.if \interpolate
.Llast\@:
    ldr     r3, [sp, #16]
    ldr     r3, [r3, #28]
    movs    r2, #0
    cmp     r3, #0
    bne     .Lsecond\@
    movs    r0, #0
    b       .Lblend\@
.endif
.Lwrap\@:
    ldr     r3, [sp, #16]
    ldr     r3, [r3, #28]
    cmp     r3, #0
    beq     .Lpcm_end
    mov     r3, r10
    subs    r4, r4, r3
    b       .Lstore\@
.endm

function la_pcm_run
    push    {r0, r1, r4-r7, lr}
    mov     r4, r8
    mov     r5, r9
    mov     r6, r10
    mov     r7, r11
    push    {r4-r7}
    mov     r6, r3
    lsls    r2, r2, #1
    adds    r2, r2, r1
    mov     r11, r2
    ldmia   r0!, {r2-r5}
    mov     r8, r3
    mov     r9, r5
    movs    r5, #40
    lsls    r5, r5, #10
    adds    r5, r5, r4
    mov     r4, r2
    ldr     r3, [r0, #8]
    mov     r10, r3
    cmp     r4, r3
    bhs     .Lpcm_end
    lsrs    r3, r3, #7
    mov     lr, r3
    ldr     r7, =la_exp
    ldr     r2, [r0, #16]
    cmp     r2, #0
    beq     .Lpcm_slave
    pcm_loop 1
.Lpcm_slave:
    /* A ring modulation slave uses the multiplier for the ring, not interpolation. */
    pcm_loop 0
.Lpcm_end:
    mov     r4, r10
.Lpcm_done:
    ldr     r2, [sp, #16]
    str     r4, [r2]
    ldr     r2, [sp, #20]
    subs    r0, r1, r2
    lsrs    r0, r0, #1
    pop     {r4-r7}
    mov     r8, r4
    mov     r9, r5
    mov     r10, r6
    mov     r11, r7
    add     sp, #8
    pop     {r4-r7, pc}
    .ltorg
    .size la_pcm_run, .-la_pcm_run

/* Sign-extend the low 14 bits of each input before multiplication. */
.macro ring_sample offset, mixed
    ldrh    r4, [r0, #\offset]
    ldrh    r5, [r1, #\offset]
    lsls    r6, r4, #18
    asrs    r6, r6, #18
    lsls    r5, r5, #18
    asrs    r5, r5, #18
    muls    r6, r5
    asrs    r6, r6, #13
.if \mixed
    adds    r6, r6, r4
.endif
    strh    r6, [r0, #\offset]
.endm

.macro ring_loop mixed
    lsrs    r2, r2, #1
    bcc     .Lpairs\@
    ring_sample 0, \mixed
    adds    r0, #2
    adds    r1, #2
    cmp     r2, #0
    beq     .Lring_done
.Lpairs\@:
    ring_sample 0, \mixed
    ring_sample 2, \mixed
    adds    r0, #4
    adds    r1, #4
    subs    r2, #1
    bne     .Lpairs\@
.endm

function la_ring
    push    {r4-r6, lr}
    cmp     r3, #0
    beq     .Lring_only
    ring_loop 1
    b       .Lring_done
.Lring_only:
    ring_loop 0
.Lring_done:
    pop     {r4-r6, pc}
    .size la_ring, .-la_ring

/* Add in offset binary. One test of the high half detects both limits.
 * Negative overflow clamps to zero and positive overflow to 65535. */
.macro pan_lane sample, gain, offset
    muls    \sample, \gain
    ldrh    r7, [r0, #\offset]
    asrs    \sample, \sample, #13
    adds    \sample, \sample, r7
    lsrs    r7, \sample, #16
    bne     .Lclip\@
.Lsave\@:
    strh    \sample, [r0, #\offset]
    .pushsection .time_critical.la_mix, "ax", %progbits
    .subsection 1
.Lclip\@:
    asrs    \sample, \sample, #31
    mvns    \sample, \sample
    b       .Lsave\@
    .popsection
.endm

.macro mix_frame offset
    mov     r6, r5
    pan_lane r5, r2, \offset
    pan_lane r6, r4, (\offset+2)
.endm

function la_mix
    push    {r4-r7, lr}
    asrs    r4, r2, #16
    sxth    r2, r2
    subs    r3, #2
    blo     .Lsingle
.Lmix:
    ldmia   r1!, {r5}
    mov     ip, r5
    sxth    r5, r5
    mix_frame 0
    mov     r5, ip
    asrs    r5, r5, #16
    mix_frame 4
    adds    r0, #8
    subs    r3, #2
    bhs     .Lmix
.Lsingle:
    adds    r3, #1
    bne     .Lmix_done
    ldrh    r5, [r1]
    sxth    r5, r5
    mix_frame 0
.Lmix_done:
    pop     {r4-r7, pc}
    .size la_mix, .-la_mix

/* A delay line is longer than a block. The caller splits runs at the
 * wrap, so the allpass sections can process their samples backwards. */
function la_allpass
    push    {r4-r5, lr}
    lsls    r2, r2, #1
    subs    r2, #2
.Lpass:
    ldrsh   r3, [r1, r2]
    ldrh    r4, [r0, r2]
    asrs    r5, r3, #1
    subs    r4, r4, r5
    strh    r4, [r1, r2]
    sxth    r4, r4
    asrs    r4, r4, #1
    adds    r4, r4, r3
    strh    r4, [r0, r2]
    subs    r2, #2
    bhs     .Lpass
    pop     {r4-r5, pc}
    .size la_allpass, .-la_allpass

/* The first comb initializes the stereo sum. The first two taps have
 * a gain of 1.5, with a separate arithmetic shift for each tap. */
.macro comb_mix stage, offset
.if \stage != 2
    asrs    r6, r7, #1
    adds    r7, r7, r6
.endif
.if \stage != 0
    ldr     r6, [r2, #\offset]
    adds    r7, r7, r6
.endif
    str     r7, [r2, #\offset]
.endm

.macro comb_loop stage
    movs    r3, #0
.Lcomb\@:
    mov     r7, r8
    muls    r6, r7
    asrs    r6, r6, #8
    ldrsh   r7, [r1, r3]
    subs    r6, r6, r7
    mov     ip, r6
    ldrsh   r6, [r0, r3]
    mov     r7, r9
    muls    r6, r7
    asrs    r6, r6, #8
    mov     r7, ip
    subs    r6, r7, r6
    sxth    r6, r6
    mov     ip, r6
    /* Only the left tap can coincide with the write pointer. */
    ldrsh   r7, [r4, r3]
    strh    r6, [r0, r3]
    comb_mix \stage, 0
    ldrsh   r7, [r5, r3]
    comb_mix \stage, 4
    mov     r6, ip
    adds    r3, #2
    adds    r2, #8
    cmp     r3, r10
    blo     .Lcomb\@
    b       .Lcomb_done
.endm

function la_comb
    push    {r4-r7, lr}
    mov     r4, r8
    mov     r5, r9
    mov     r6, r10
    push    {r4-r6}
    lsls    r3, r3, #1
    mov     r10, r3
    ldr     r3, [r0, #16]
    mov     r8, r3
    ldr     r3, [r0, #20]
    mov     r9, r3
    ldr     r3, [r0, #24]
    ldr     r4, [r0, #4]
    ldr     r5, [r0, #8]
    ldr     r6, [r0, #12]
    ldr     r0, [r0]
    cmp     r3, #1
    blo     .Lcomb_first
    beq     .Lcomb_second
    comb_loop 2
.Lcomb_first:
    comb_loop 0
.Lcomb_second:
    comb_loop 1
.Lcomb_done:
    mov     r0, r6
    pop     {r4-r6}
    mov     r8, r4
    mov     r9, r5
    mov     r10, r6
    pop     {r4-r7, pc}
    .size la_comb, .-la_comb

/* One half of a log-sine cycle. Bit 19 carries the sign separately. */
.macro sine_log result, phase
    lsls    \result, \phase, #13
    lsrs    \result, \result, #22
    lsls    \result, \result, #1
    ldrh    \result, [r7, \result]
.endm

/* r0 = unsigned log attenuation, r5 = 0 or -1. A shift of 32 or more
 * yields silence. Even the largest attenuation fits in the shift byte. */
.macro signed_exp
    lsls    r1, r0, #20
    lsrs    r1, r1, #19
    ldrh    r1, [r6, r1]
    lsrs    r0, r0, #12
    lsrs    r1, r1, r0
    eors    r1, r5
    subs    r0, r1, r5
.endm

/* Fractional part of 2^(12 + x/4096) for the LA32 cutoff. */
.macro exp_mantissa result, x
    mvns    \result, \x
    lsls    \result, \result, #20
    lsrs    \result, \result, #19
    ldrh    \result, [r6, \result]
.endm

.macro exp_up result, x, tmp
    exp_mantissa \result, \x
    lsrs    \tmp, \x, #12
    lsls    \result, \result, \tmp
.endm

.equ STEP,      0
.equ DA,        4
.equ DC,        8
.equ FACTOR,   12
.equ HALF,     16
.equ WIDTH,    20
.equ RES,      24
.equ DECAY,    28
.equ SAW,      32
.equ KEY,      36
.equ LOCAL,    40

/* Below cutoff 128 the two slopes join into one sine. If the entire
 * resonance envelope rounds to zero, a mirrored lookup gives both slopes. */
.macro low_cut saw
.Llow\@:
    lsls    r1, r4, #1
    lsrs    r1, r1, #22
    lsls    r1, r1, #1
    ldrh    r0, [r7, r1]
.if \saw
    mov     r5, ip
    eors    r1, r5
    ldrh    r1, [r7, r1]
    adds    r0, r0, r1
    /* The sine and cosine signs differ in quadrants two and four. */
    lsls    r5, r4, #1
    asrs    r5, r5, #31
.else
    asrs    r5, r4, #31
.endif
    lsrs    r1, r2, #10
    adds    r0, r0, r1
    lsrs    r1, r3, #9
    adds    r0, r0, r1
    signed_exp
    mov     r1, r11
    strh    r0, [r1]
    adds    r1, #2
    mov     r11, r1
    add     r4, r8
    add     r2, r9
    add     r3, r10
    cmp     r1, lr
    blo     .Llow\@
    mov     r8, r4
    b       .Lsynth_done
.endm

.macro synth_wave saw
    /* The previous sample's cutoff sets the current half-wave geometry. */
    mov     r4, r8
    lsrs    r4, r4, #20
    ldr     r0, [sp, #FACTOR]
    lsrs    r2, r0, #4
    muls    r4, r2
    ldr     r1, [sp, #HALF]
    movs    r5, #0
    cmp     r4, r1
    blo     .Lhalf\@
    subs    r4, r4, r1
    lsls    r0, r0, #8
    subs    r1, r0, r1
    mvns    r5, r5
.Lhalf\@:
    /* r4 is local to the half-wave. Its first and last 2^18 ticks
     * are curved. Only the falling edge squares the resonance window. */
    lsrs    r0, r4, #18
    beq     .Lrise\@
    subs    r1, r1, r4
    subs    r1, #1
    lsrs    r0, r1, #18
    bne     .Lflat\@
    lsrs    r1, r1, #9
    lsls    r1, r1, #1
    ldrh    r1, [r7, r1]
    lsls    r2, r1, #1
    b       .Lwindow\@
.Lrise\@:
    lsrs    r1, r4, #9
    lsls    r1, r1, #1
    ldrh    r1, [r7, r1]
    mov     r2, r1
    b       .Lwindow\@
.Lflat\@:
    movs    r1, #0
    movs    r2, #0
.Lwindow\@:
    ldr     r0, [sp, #DECAY]
    subs    r0, r0, r5
    lsrs    r3, r4, #4
    muls    r0, r3
    lsrs    r0, r0, #8
    adds    r2, r2, r0
    ldr     r0, [sp, #RES]
    adds    r2, r2, r0
    mov     r3, r9
    lsrs    r3, r3, #10
.if \saw < 0
    ldr     r0, [sp, #SAW]
    cmp     r0, #0
    beq     .Lsquare\@
.endif
.if \saw != 0
    /* Multiplication by a synchronous cosine is addition in log space. */
    movs    r0, #1
    lsls    r0, r0, #30
    add     r0, r8
    mov     ip, r1
    asrs    r1, r0, #31
    eors    r5, r1
    lsls    r0, r0, #1
    lsrs    r0, r0, #22
    lsls    r0, r0, #1
    ldrh    r0, [r7, r0]
    adds    r3, r3, r0
    mov     r1, ip
.endif
.Lsquare\@:
    adds    r1, r1, r3
    adds    r2, r2, r3
.endm

/* r1 and ip hold the two attenuations. Keep the sign of the main wave
 * for the damped sine, which changes sign again every half period. */
.macro synth_store fixed=0
    mov     r0, r1
    signed_exp
    mov     r2, ip
    mov     ip, r0
    movs    r3, #13
    lsls    r3, r3, #12
    cmp     r2, r3
    bge     .Lout\@
    sine_log r0, r4
    adds    r0, r0, r2
    lsls    r4, r4, #12
    asrs    r4, r4, #31
    eors    r5, r4
    signed_exp
    add     r0, ip
.Lout\@:
    mov     r1, r11
    strh    r0, [r1]
    adds    r1, #2
    mov     r11, r1
    cmp     r1, lr
.if \fixed
    ldr     r0, [sp, #DA]
    add     r8, r10
    add     r9, r0
.else
    mov     r1, sp
    ldmia   r1!, {r0, r2, r3}
    add     r8, r0
    add     r9, r2
    add     r10, r3
.endif
.endm

/* The first octave adds a log-sine to the resonance attenuation. */
.macro bright_loop saw
.Lfast\@:
    synth_wave \saw
    mov     r0, r10
    lsrs    r0, r0, #10
    lsrs    r3, r0, #12
    beq     .Lfirst_octave\@
.Lfactor\@:
    mov     ip, r2
    exp_mantissa r2, r0
    lsls    r2, r2, r3
    str     r2, [sp, #FACTOR]
    ldr     r3, [sp, #WIDTH]
    cmp     r3, #0
    beq     .Lcenter\@
    subs    r0, r0, r3
    blo     .Lshort\@
    exp_up  r2, r0, r3
.Lcenter\@:
    lsls    r2, r2, #7
.Lhalf_ready\@:
    str     r2, [sp, #HALF]
    synth_store
    blo     .Lfast\@
    b       .Lsynth_done
.Lshort\@:
    movs    r2, #1
    lsls    r2, r2, #19
    b       .Lhalf_ready\@
.Lfirst_octave\@:
    lsrs    r3, r0, #3
    lsls    r3, r3, #1
    ldrh    r3, [r7, r3]
    adds    r2, r2, r3
    movs    r3, #0
    b       .Lfactor\@
.endm

.macro fixed_loop saw
.Lfixed\@:
    synth_wave \saw
    mov     ip, r2
    synth_store 1
    blo     .Lfixed\@
    b       .Lsynth_done
.endm

/* Left-align the 20-bit phase. The add then wraps at one period, and bit
 * 31 gives the sign. r9 = attenuation, r10 = cutoff, r11 = dst, lr = end. */
function la_synth_run
    push    {r0, r4-r7, lr}
    mov     r4, r8
    mov     r5, r9
    mov     r6, r10
    mov     r7, r11
    push    {r4-r7}
    sub     sp, #LOCAL
    mov     r11, r1
    lsls    r2, r2, #1
    adds    r2, r2, r1
    mov     lr, r2
    ldmia   r0!, {r2-r7}
    lsls    r2, r2, #12
    lsls    r3, r3, #12
    mov     r8, r2
    str     r3, [sp, #STEP]
    mov     r9, r4
    str     r5, [sp, #DA]
    movs    r1, #1
    lsls    r1, r1, #25
    subs    r6, r6, r1
    mov     r10, r6
    str     r7, [sp, #DC]
    ldmia   r0!, {r2-r7}
    str     r2, [sp, #FACTOR]
    str     r3, [sp, #HALF]
    str     r4, [sp, #WIDTH]
    movs    r1, #1
    lsls    r1, r1, #12
    subs    r5, r5, r1
    str     r5, [sp, #RES]
    str     r6, [sp, #DECAY]
    str     r7, [sp, #SAW]
    movs    r1, #1
    rsbs    r1, r1, #0
    str     r1, [sp, #KEY]
    ldr     r6, =la_exp
    ldr     r7, =la_sin

    movs    r0, #1
    lsls    r0, r0, #12
    cmp     r2, r0
    bne     .Lselect
    lsls    r0, r0, #7
    cmp     r3, r0
    bne     .Lselect
    mov     r3, r10
    rsbs    r3, r3, #0
    bmi     .Lselect
    mov     r0, lr
    mov     r1, r11
    subs    r0, r0, r1
    lsrs    r0, r0, #1
    subs    r0, #1
    mov     r2, r3
    ldr     r1, [sp, #DC]
    cmp     r1, #0
    ble     .Lloss
    muls    r1, r0
    subs    r2, r2, r1
    bmi     .Lselect
.Lloss:
    lsrs    r2, r2, #9
    adds    r5, r5, r2
    mov     r2, r9
    ldr     r1, [sp, #DA]
    cmp     r1, #0
    bge     .Lamp
    muls    r0, r1
    adds    r2, r2, r0
.Lamp:
    lsrs    r2, r2, #10
    adds    r5, r5, r2
    /* The extra attenuation is at least 31743. At 13 << 12 the
     * unlogged value cannot reach one, even at peak amplitude. */
    movs    r0, #21
    lsls    r0, r0, #10
    cmp     r5, r0
    ble     .Lselect
    mov     r4, r8
    mov     r2, r9
    mov     r9, r1
    ldr     r0, [sp, #STEP]
    mov     r8, r0
    ldr     r0, [sp, #DC]
    rsbs    r0, r0, #0
    mov     r10, r0
    ldr     r0, [sp, #SAW]
    cmp     r0, #0
    bne     .Llow_saw
    low_cut 0
.Llow_saw:
    movs    r0, #1
    lsls    r0, r0, #10
    mov     ip, r0
    low_cut 1
    .ltorg

.Lselect:
    /* A linear ramp that stays within one log step has constant geometry. */
    mov     r0, r10
    cmp     r0, #0
    bmi     .Lsynth
    ldr     r1, [sp, #DC]
    cmp     r1, #0
    beq     .Lgo_fixed
    mov     r2, lr
    mov     r3, r11
    subs    r2, r2, r3
    lsrs    r2, r2, #1
    subs    r2, #1
    muls    r1, r2
    adds    r1, r1, r0
    mov     r2, r0
    eors    r2, r1
    lsrs    r2, r2, #10
    beq     .Lgo_fixed
    lsrs    r2, r0, #22
    cmp     r2, #7
    bhs     .Lsynth
    lsrs    r2, r1, #22
    cmp     r2, #7
    bhs     .Lsynth
    /* Slow ramps repeat cutoff >> 10 across samples; .Lsynth caches KEY. */
    ldr     r2, [sp, #DC]
    adds    r2, #255
    adds    r2, #255
    lsrs    r2, r2, #10
    beq     .Lsynth
    ldr     r1, [sp, #SAW]
    cmp     r1, #0
    beq     .Lgo_square
    b       .Lfast_saw
.Lgo_square:
    b       .Lfast_square
.Lgo_fixed:
    b       .Lfixed

.Lsynth:
    synth_wave -1
    mov     r0, r10
    /* The cutoff is relative to 128. One unsigned shift separates the
     * transition band, the six bright octaves and both outer ranges. */
    lsrs    r3, r0, #22
    beq     .Ltransition
    cmp     r3, #7
    blo     .Lbright
    cmp     r0, #0
    bge     .Lcap
    rsbs    r0, r0, #0
    lsrs    r0, r0, #9
    adds    r1, r1, r0
    adds    r2, r2, r0
    ldr     r3, =31743
    adds    r2, r2, r3
    movs    r0, #0
    b       .Llevels
.Ltransition:
    lsrs    r3, r0, #13
    lsls    r3, r3, #1
    ldrh    r3, [r7, r3]
    adds    r2, r2, r3
.Lbright:
    lsrs    r0, r0, #10
    b       .Llevels
.Lcap:
    movs    r0, #7
    lsls    r0, r0, #12
.Llevels:
    mov     ip, r2
    ldr     r3, [sp, #KEY]
    cmp     r0, r3
    beq     .Llinear
    str     r0, [sp, #KEY]
    exp_up  r2, r0, r3
    str     r2, [sp, #FACTOR]
    ldr     r3, [sp, #WIDTH]
    cmp     r3, #0
    beq     .Lhalf_factor
    subs    r0, r0, r3
    bls     .Lsymmetry
    exp_up  r2, r0, r3
.Lhalf_factor:
    lsls    r2, r2, #7
    b       .Lsplit
.Lsymmetry:
    movs    r2, #1
    lsls    r2, r2, #19
.Lsplit:
    str     r2, [sp, #HALF]
.Llinear:
    synth_store
    bhs     .Lsynth_done
    b       .Lsynth
.Lsynth_done:
    ldr     r0, [sp, #(LOCAL+16)]
    mov     r1, r8
    lsrs    r1, r1, #12
    str     r1, [r0]
    ldr     r1, [sp, #FACTOR]
    ldr     r2, [sp, #HALF]
    str     r1, [r0, #24]
    str     r2, [r0, #28]
    add     sp, #LOCAL
    pop     {r4-r7}
    mov     r8, r4
    mov     r9, r5
    mov     r10, r6
    mov     r11, r7
    add     sp, #4
    pop     {r4-r7, pc}
    .ltorg
.Lfast_square:
    bright_loop 0
.Lfast_saw:
    bright_loop 1
.Lfixed:
    lsrs    r0, r0, #10
    lsrs    r1, r0, #12
    bne     .Lfixed_bright
    lsrs    r1, r0, #3
    lsls    r1, r1, #1
    ldrh    r1, [r7, r1]
    ldr     r2, [sp, #RES]
    adds    r1, r1, r2
    str     r1, [sp, #RES]
    b       .Lfixed_start
.Lfixed_bright:
    cmp     r1, #7
    blo     .Lfixed_start
    movs    r0, #7
    lsls    r0, r0, #12
.Lfixed_start:
    /* Only the first sample uses the geometry from the preceding run. */
    mov     r10, r0
    synth_wave -1
    mov     ip, r2
    mov     r0, r10
    exp_up  r2, r0, r3
    str     r2, [sp, #FACTOR]
    ldr     r3, [sp, #WIDTH]
    subs    r0, r0, r3
    asrs    r3, r0, #31
    bics    r0, r3
    exp_up  r2, r0, r3
    lsls    r2, r2, #7
    str     r2, [sp, #HALF]
    ldr     r0, [sp, #STEP]
    mov     r10, r0
    synth_store 1
    blo     .Lfixed_more
    b       .Lsynth_done
.Lfixed_more:
    ldr     r0, [sp, #SAW]
    cmp     r0, #0
    beq     .Lfixed_square
    fixed_loop 1
.Lfixed_square:
    fixed_loop 0
    .size la_synth_run, .-la_synth_run
