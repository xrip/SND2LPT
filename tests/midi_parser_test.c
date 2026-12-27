/* Host test. Compare byte parsing with the pre-fast-path reference and check MT-32 SysEx remap. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../py32/midi_synth.c"

static void reference_byte(midi_synth_t *m, int *sysex, uint8_t byte) {
    if (byte >= 0xF8u) return;
    if (byte == 0xF0u) {
        *sysex = 1;
        m->run_status = m->msg_len = 0;
        m->sysex_state = SYSEX_MFR;
        return;
    }
    if (byte == 0xF7u) {
        *sysex = 0;
        if (m->sysex_state == SYSEX_MT32_DATA) midi_sysex_byte(m, byte);
        m->sysex_state = SYSEX_IDLE;
        return;
    }
    if (*sysex && byte < 0x80u) {
        if (m->sysex_state != SYSEX_IDLE) {
            midi_sysex_byte(m, byte);
        }
        return;
    }
    *sysex = 0;
    m->sysex_state = SYSEX_IDLE;

    if (byte >= 0x80u) {
        m->msg[0] = byte;
        m->msg_pos = 1;
        if (byte < 0xF0u) {
            m->run_status = byte;
            m->msg_len = byte >= 0xC0u && byte < 0xE0u ? 2 : 3;
        } else {
            m->run_status = 0;
            m->msg_len = byte == 0xF2u ? 3 : (byte == 0xF1u || byte == 0xF3u ? 2 : 0);
        }
        return;
    }

    if (!m->msg_len) {
        if (!m->run_status) return;
        m->msg[0] = m->run_status;
        m->msg_pos = 1;
        m->msg_len = m->run_status >= 0xC0u && m->run_status < 0xE0u ? 2 : 3;
    }
    m->msg[m->msg_pos++] = byte;
    if (m->msg_pos >= m->msg_len) {
        if (m->msg[0] < 0xF0u) {
            midi_route(m, m->msg[0], m->msg[1], m->msg_len == 3 ? m->msg[2] : 0);
        }
        m->msg_len = 0;
    }
}

static void send_bytes(midi_synth_t *m, const uint8_t *buf, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        midi_synth_write_byte(m, buf[i]);
    }
}

static void check_mt32_remap(void) {
    static const uint8_t yamaha[] = {0xF0, 0x43, 0x10, 0x16, 0x12, 0x3C, 0x64, 0xF7};
    static const uint8_t mt32[] = {0xF0, 0x41, 0xF8, 0x10, 0x16, 0xF8, 0x12, 0x20, 0x00, 0x00, 0x48, 0x69, 0xF7};
    static const uint8_t gs[] = {0xF0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x00, 0x7F, 0x00, 0x41, 0xF7};
    static const uint8_t gm_on[] = {0xF0, 0x7E, 0x7F, 0x09, 0x01, 0xF7};
    static const uint8_t pc_gm[] = {0xC1, 8};
    static const uint8_t pc_mt32[] = {0xC1, 8, 0xC2, 59, 0xC3, 88, 0xC4, 112};
    static const uint8_t cc121[] = {0xB1, 0x79, 0x00};

    midi_synth_t m;
    midi_synth_reset(&m);
    assert(m.mt32_mode == 0 && m.chan[1].bend_range == 2);
    for (unsigned i = 0; i < 128u; ++i) {
        assert(k_mt32_to_gm[i] < 128u);
    }

    send_bytes(&m, pc_gm, sizeof(pc_gm));
    assert(m.chan[1].program == 8);

    send_bytes(&m, yamaha, sizeof(yamaha));
    assert(m.mt32_mode == 0 && m.active_mask == 0);

    send_bytes(&m, mt32, sizeof(mt32));
    assert(m.mt32_mode == 1 && m.chan[0].bend_range == 12 && m.chan[15].bend_range == 12);

    send_bytes(&m, pc_mt32, sizeof(pc_mt32));
    assert(m.chan[1].program == 16 && m.chan[2].program == 24 &&
           m.chan[3].program == 56 && m.chan[4].program == 47);

    send_bytes(&m, cc121, sizeof(cc121));
    assert(m.chan[1].bend_range == 12);

    send_bytes(&m, gs, sizeof(gs));
    assert(m.mt32_mode == 0 && m.chan[1].bend_range == 2);

    send_bytes(&m, mt32, sizeof(mt32));
    send_bytes(&m, gm_on, sizeof(gm_on));
    assert(m.mt32_mode == 0 && m.chan[1].bend_range == 2);

    send_bytes(&m, mt32, sizeof(mt32));
    midi_synth_write_cmd(&m, 0xFFu);
    assert(m.mt32_mode == 0 && m.chan[1].bend_range == 2);
}

int main(void) {
    static const uint8_t stream[] = {
        0x90, 60, 0xF8, 100, 61, 0xFF, 99, 62, 0xF0, 1, 0xFA, 2, 0xF7, 3, 4,
        0xC2, 16, 17, 0xF1, 0xFB, 2, 3, 0xF2, 1, 0xFC, 2, 3, 0xF3, 4, 5,
        0x90, 62, 0xF4, 100, 0xF5, 42, 0xF6, 5, 0xF0, 0xFD, 0x90, 63, 80,
        64, 0xF7, 90, 65, 0xF9, 100, 0xD0, 20, 0xFE, 30,
        0xF0, 0x41, 0x10, 0x16, 0x12, 0x20, 0xF7, 0xC1, 8,
        0xF0, 0x41, 0x10, 0x16, 0x12, 0x10, 0, 0x0D, 0, 0xF8, 0x63, 0xF7, 0xC0, 8, 59,
        0xF0, 0x7E, 0x7F, 0x09, 0x01, 0xF7, 0xC1, 8
    };
    check_mt32_remap();
    midi_synth_t ref, actual;
    midi_synth_reset(&ref);
    midi_synth_reset(&actual);
    int sysex = 0;
    uint32_t seed = 42;
    for (unsigned i = 0; i < 1000000u; ++i) {
        seed = seed * 1664525u + 1013904223u;
        uint8_t byte = i < sizeof(stream) ? stream[i] : (uint8_t)(seed >> 24);
        reference_byte(&ref, &sysex, byte);
        midi_synth_write_byte(&actual, byte);
        if (memcmp(&ref, &actual, sizeof(ref))) {
            fprintf(stderr, "MIDI parser mismatch at byte %u (0x%02X)\n", i, byte);
            return 1;
        }
    }
    puts("MIDI parser and MT-32 remap matched 1,000,000 input bytes");
    return 0;
}
