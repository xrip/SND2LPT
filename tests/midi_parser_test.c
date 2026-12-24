/* Host test. Compare each byte with the parser before the running-status fast path. */
#include <stdio.h>
#include <string.h>
#include "../py32/midi_synth.c"

static void reference_byte(midi_synth_t *m, int *sysex, uint8_t byte) {
    if (byte >= 0xF8u) return;
    if (byte == 0xF0u) {
        *sysex = 1;
        m->run_status = m->msg_len = 0;
        return;
    }
    if (byte == 0xF7u) {
        *sysex = 0;
        return;
    }
    if (*sysex && byte < 0x80u) return;
    *sysex = 0;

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
            midi_dispatch(m, m->msg[0], m->msg[1], m->msg_len == 3 ? m->msg[2] : 0);
        }
        m->msg_len = 0;
    }
}

int main(void) {
    static const uint8_t stream[] = {
        0x90, 60, 0xF8, 100, 61, 0xFF, 99, 62, 0xF0, 1, 0xFA, 2, 0xF7, 3, 4,
        0xC2, 16, 17, 0xF1, 0xFB, 2, 3, 0xF2, 1, 0xFC, 2, 3, 0xF3, 4, 5,
        0x90, 62, 0xF4, 100, 0xF5, 42, 0xF6, 5, 0xF0, 0xFD, 0x90, 63, 80,
        64, 0xF7, 90, 65, 0xF9, 100, 0xD0, 20, 0xFE, 30
    };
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
    puts("MIDI parser matched 1,000,000 input bytes");
    return 0;
}
