/* Host regression test. Build with cc -O2 -std=c11 tests/ay_synth_test.c */
#include <assert.h>
#include <stdio.h>
#include "../py32/ay_synth.c"

static void check_steps(void) {
    for (uint32_t per = 1; per <= 65535; ++per) {
        for (uint32_t cnt = per; cnt < per + 112; ++cnt) {
            assert(ay_steps(cnt, per) == cnt / per);
        }
        /* A period change can leave an old count above the new period. */
        assert(ay_steps(65534u + 112u, per) == (65534u + 112u) / per);
    }
}

static void check_noise(void) {
    ay8930_chip_t chip = {0};
    for (unsigned expanded = 0; expanded <= 1; ++expanded) {
        chip.mode = expanded ? 10 : 0;
        for (uint32_t seed = 0; seed < (1u << 17); ++seed) {
            uint32_t ticks = 6u + (seed & 1u);
            chip.rng = seed;
            chip.noise_pre = (seed >> 1) & 1u;
            chip.noise_out = 0;
            chip.noise_cnt = (seed >> 2) % 9u;
            ay8930_chip_t ref = chip;
            for (unsigned i = 0; i < ticks + ref.noise_cnt; ++i) {
                ref.noise_pre ^= 1u;
                if (expanded) ref.noise_out ^= 1u;
                if (expanded || !ref.noise_pre) ay_rng_tick(&ref);
            }
            ay_chip_step_mix(&chip, ticks);
            assert(chip.noise_cnt == 0 && chip.noise_pre == ref.noise_pre);
            assert(chip.noise_out == ref.noise_out && chip.rng == ref.rng);
        }
    }
}

static void check_envelopes(void) {
    for (uint8_t shape = 0; shape < 16; ++shape) {
        for (uint32_t steps = 1; steps <= 129; ++steps) {
            ay_env_t e = {.period = 3, .count = 3 * steps - 1};
            ay_env_set_shape(&e, shape);
            ay_env_t ref = e;
            for (uint32_t i = 0; i < steps && !ref.holding; ++i) {
                if (--ref.step < 0) {
                    if (ref.alt) ref.attack ^= 31u;
                    ref.holding = ref.hold;
                    ref.step = ref.hold ? 0 : 31;
                }
            }
            ay_step_env(&e, 3);
            assert(e.step == ref.step && e.attack == ref.attack && e.holding == ref.holding);
            assert(e.vol == (ref.step ^ ref.attack));
            assert(e.count == (ref.holding ? 0u : 2u));
        }
    }
}

int main(void) {
    check_steps();
    check_noise();
    check_envelopes();
    puts("AY counter, noise and envelope tests passed");
    return 0;
}
