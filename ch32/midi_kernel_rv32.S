/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/*
 * Hand-tuned RV32EC 0-WS .ramfunc 16-sample log-domain melodic MIDI mixer.
 * Zero hardware multiplies: uses odd-symmetric half-wave log tables (256 steps/oct).
 *
 * Call:
 *   midi_melodic16_rv32(v, wave, exp256, acc_main, acc_other, pan_other_log)
 *     a0 = midi_voice_t *v
 *     a1 = const int16_t *wave       (256 entries, bit 15 = polarity flip, max atten 0xA00)
 *     a2 = const uint16_t *exp256    (256 entries, 32512 * 2^(-f/256))
 *     a3 = int32_t *acc_main         (16-word unity-gain or mono accumulator)
 *     a4 = int32_t *acc_other        (NULL for mono/hard-pan, else panned accumulator)
 *     a5 = uint32_t pan_other_log    (0..0x5FE extra attenuation on acc_other)
 *
 * Struct offsets (verified via _Static_assert in midi_synth.c):
 *   +12 = phase (uint32_t)
 *   +16 = phase_inc (uint32_t)
 *   +20 = u.mel.log_gain_q4 (uint16_t, 0..0xF000)
 *   +22 = u.mel.log_ginc (int16_t)
 */

    .section .ramfunc.midi_melodic16_rv32, "ax", @progbits
    .align 2
    .global midi_melodic16_rv32
    .type midi_melodic16_rv32, @function

midi_melodic16_rv32:
    addi    sp, sp, -24
    sw      ra, 20(sp)
    sw      s0, 16(sp)
    sw      s1, 12(sp)
    sw      tp, 8(sp)
    sw      a0, 0(sp)           /* save v pointer */

    mv      t0, a0              /* v */
    mv      a0, a3              /* a0 = acc_main */
    mv      s1, a4              /* s1 = acc_other (NULL if mono) */
    mv      tp, a5              /* tp = pan_other_log */

    lw      a3, 12(t0)          /* a3 = phase */
    lw      a4, 16(t0)          /* a4 = phase_inc */
    lhu     a5, 20(t0)          /* a5 = log_gain_q4 */
    lh      s0, 22(t0)          /* s0 = log_ginc */

    addi    t2, a0, 64          /* acc_main_end = acc_main + 16 * 4 */
    bnez    s1, .Lstereo_setup

/* -------- Path 1: Mono / centered / hard-panned voice -------- */
    mv      s1, t2              /* s1 = acc_main_end */
.Lmono_loop:
    srai    t1, a3, 31          /* half-wave sign: 0 or -1 */
    srli    t0, a3, 23          /* idx = 0..511 */
    add     a3, a3, a4          /* phase += phase_inc */
    xor     t0, t0, t1
    sub     t0, t0, t1          /* mirror neg half: 256->0, 257->255, 511->1 */
    andi    t0, t0, 255
    slli    t0, t0, 1
    add     t0, a1, t0
    lh      t0, 0(t0)           /* signed log-wave entry */
    srai    t2, t0, 31          /* entry polarity flip */
    xor     t0, t0, t2          /* wave atten (0..0xA00) */
    xor     t1, t1, t2          /* final sign mask */

    add     a5, a5, s0          /* log_gain_q4 += log_ginc */
    srli    t2, a5, 4           /* log_gain (0..0xF00) */
    add     t0, t0, t2          /* total atten (0..0x1900, shift <= 25) */

    andi    t2, t0, 255
    slli    t2, t2, 1
    add     t2, a2, t2
    lhu     t2, 0(t2)           /* exp256[atten & 255] */
    srli    t0, t0, 8           /* octave shift (0..25, shifts >= 15 yield 0) */
    srl     t0, t2, t0          /* linear magnitude */
    xor     t0, t0, t1          /* 1's-complement sign (within 1 LSB of 2's comp) */

    lw      t2, 0(a0)
    add     t2, t2, t0
    sw      t2, 0(a0)
    addi    a0, a0, 4
    bne     a0, s1, .Lmono_loop
    j       .Ldone

/* -------- Path 2: Stereo panned voice (one side unity, other +pan_other_log) -------- */
.Lstereo_setup:
    sw      t2, 4(sp)           /* save acc_main_end */
.Lstereo_loop:
    srai    t1, a3, 31          /* half-wave sign: 0 or -1 */
    srli    t0, a3, 23          /* idx = 0..511 */
    add     a3, a3, a4          /* phase += phase_inc */
    xor     t0, t0, t1
    sub     t0, t0, t1
    andi    t0, t0, 255
    slli    t0, t0, 1
    add     t0, a1, t0
    lh      t0, 0(t0)           /* signed log-wave entry */
    srai    t2, t0, 31
    xor     t0, t0, t2          /* wave atten (0..0xA00) */
    xor     t1, t1, t2          /* final sign mask */

    add     a5, a5, s0          /* log_gain_q4 += log_ginc */
    srli    t2, a5, 4           /* log_gain (0..0xF00) */
    add     t0, t0, t2          /* main atten (0..0x1900) */

    /* Unity-gain (main) channel */
    andi    t2, t0, 255
    slli    t2, t2, 1
    add     t2, a2, t2
    lhu     t2, 0(t2)
    srli    ra, t0, 8
    srl     t2, t2, ra
    xor     t2, t2, t1
    lw      ra, 0(a0)
    add     ra, ra, t2
    sw      ra, 0(a0)
    addi    a0, a0, 4

    /* Panned (other) channel: total atten <= 0x1EFE (shift <= 30 < 32) */
    add     t0, t0, tp
    andi    t2, t0, 255
    slli    t2, t2, 1
    add     t2, a2, t2
    lhu     t2, 0(t2)
    srli    t0, t0, 8
    srl     t0, t2, t0
    xor     t0, t0, t1
    lw      ra, 0(s1)
    add     ra, ra, t0
    sw      ra, 0(s1)
    addi    s1, s1, 4

    lw      t2, 4(sp)
    bne     a0, t2, .Lstereo_loop

.Ldone:
    lw      t0, 0(sp)           /* restore v pointer */
    sw      a3, 12(t0)          /* v->phase */
    sh      a5, 20(t0)          /* v->u.mel.log_gain_q4 */

    lw      tp, 8(sp)
    lw      s1, 12(sp)
    lw      s0, 16(sp)
    lw      ra, 20(sp)
    addi    sp, sp, 24
    ret

    .size midi_melodic16_rv32, . - midi_melodic16_rv32
