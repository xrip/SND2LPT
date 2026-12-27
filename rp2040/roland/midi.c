/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Native MIDI and parameter memory based on Munt. See NOTICE.md. */
#include <string.h>
#include "roland.h"

/* Stage a complete bank M write. No parameter changes until the checksum passes. */
static _Alignas(4) struct {
    uint8_t status; /* The seven-byte header then puts the payload on a word boundary. */
    uint8_t data[sizeof la.memory + 8];
    uint16_t size;
    uint8_t first, pending, sum;
} parser;
static uint8_t timbre_max[sizeof(LaSlot)];

void la_parser_reset(void) {
    parser.size = 0;
    parser.status = parser.pending = 0;
    memcpy(timbre_max, la.bank->timbre_max, 14);
    for (unsigned i = 0; i < 4; ++i) {
        memcpy(timbre_max + 14 + i * sizeof(LaParam), la.bank->timbre_max + 14, sizeof(LaParam));
    }
}

static void write_bytes(void *dst, unsigned size, unsigned stride, const uint8_t *limits,
                        unsigned offset, const uint8_t *data, unsigned length) {
    if (offset >= size) return;
    if (length > size - offset) length = size - offset;
    unsigned field = offset % stride;
    for (unsigned i = 0; i < length; ++i) {
        uint8_t max = limits[field];
        if (max) ((uint8_t *)dst)[offset + i] = data[i] > max ? max : data[i];
        if (++field == stride) field = 0;
    }
}

static void global_write(unsigned addr, const uint8_t *data, unsigned length) {
    ++la.level_version;
    unsigned off = addr & 0x3FFFu;
    const LaBank *bank = la.bank;
    switch (addr >> 14) {
    case 3: /* Patch temporary and rhythm setup are contiguous. */
        if (off < sizeof la.temp) {
            unsigned n = sizeof la.temp - off;
            if (n > length) n = length;
            write_bytes(la.temp, sizeof la.temp, sizeof(LaTemp), bank->patch_max, off, data, n);
            for (unsigned i = off / 16; i < LA_DRUMS && i * 16 < off + n; ++i) {
                if (off <= i * 16 + 2) la_set_timbre(i);
            }
            off += n;
            data += n;
            length -= n;
        }
        if (length) {
            write_bytes(la.rhythm, sizeof la.rhythm, sizeof(LaRhythm), bank->rhythm_max,
                        off - sizeof la.temp, data, length);
        }
        break;
    case 4:
        write_bytes(la.tones, sizeof la.tones, sizeof(LaTimbre), timbre_max, off, data, length);
        break;
    case 5:
        write_bytes(la.patches, sizeof la.patches, sizeof(LaPatch), bank->patch_max, off, data, length);
        break;
    case 8:
        /* Bank M has already passed the range and checksum tests in the parser. */
        if (length > sizeof la.memory - off) length = sizeof la.memory - off;
        memcpy((uint8_t *)la.memory + off, data, length);
        break;
    case 0x10: {
        int old_mode = la.system.mode;
        bool was_off = !(la.system.time || la.system.level);
        write_bytes(&la.system, sizeof la.system, sizeof la.system, bank->system_max, off, data, length);
        if (!off) la.tune = ((la.system.tune - 64) * 171) >> 6;
        if (old_mode != la.system.mode || was_off != !(la.system.time || la.system.level)) la_reverb_reset();
        for (unsigned p = 0; p < LA_PARTS; ++p) {
            if (off <= 13 + p && 13 + p < off + length) la_reset_part(p);
        }
        break;
    }
    }
}

static void sysex(void) {
    const uint8_t *s = parser.data;
    unsigned n = parser.size;
    if (n < 6 || s[0] != 0x41 || s[1] > 16 || s[2] != 0x16) return;
    if (s[3] != 0x12 && s[3] != 0x42) return;
    if (parser.sum & 127u) return;
    la.event = 1;
    if (s[4] == 127) {
        la_reset(la.model);
        return;
    }
    if (n < 9) return;
    unsigned addr = (s[4] << 14) | (s[5] << 7) | s[6];
    const uint8_t *data = s + 7;
    unsigned length = n - 8;
    if (s[1] == 16) {
        global_write(addr, data, length);
    } else if (s[4] == 1) {
        global_write((3u << 14) + sizeof la.temp + (addr & 0x3FFFu), data, length);
    } else if (s[4] == 0 || s[4] == 2) {
        /* Channel-addressed DT1 can target several parts at the same time. */
        unsigned stride = s[4] ? sizeof(LaTimbre) : sizeof(LaTemp);
        unsigned base = ((s[4] ? 4u : 3u) << 14) + (addr & 0x3FFFu);
        bool matched = false;
        for (unsigned p = 0; p < LA_PARTS; ++p) {
            if (la.system.channel[p] == s[1]) {
                global_write(base + (p == LA_DRUMS ? 0 : p * stride), data, length);
                matched = true;
            }
        }
        if (!matched) global_write(base, data, length);
    }
}

void la_midi(uint8_t byte) {
    if (byte >= 0xF8) return;
    if (byte & 0x80) {
        if (byte == 0xF7 && parser.status == 0xF0) sysex();
        parser.size = 0;
        parser.sum = 0;
        parser.status = byte <= 0xF0 ? byte : 0;
        parser.pending = 0;
    } else if (parser.status == 0xF0) {
        unsigned n = parser.size;
        if (n == sizeof parser.data) {
            parser.status = 0;
            return;
        }
        if (n >= 4) parser.sum += byte;
        /* Spread validation over the upload. A scan of all 64 timbres at F7
         * would take longer than the DMA buffer. Each padded slot is 256 bytes. */
        if (n >= 7 && parser.data[4] == 8) {
            uint8_t field = (parser.data[5] << 7) + parser.data[6] + n - 7;
            if (byte > timbre_max[field]) byte = timbre_max[field];
        }
        parser.data[n] = byte;
        parser.size = n + 1;
    } else if (parser.status) {
        if ((parser.status & 0xE0) == 0xC0) {
            la_message(parser.status, byte, 0);
        } else if (parser.pending) {
            parser.pending = 0;
            la_message(parser.status, parser.first, byte);
        } else {
            parser.first = byte;
            parser.pending = 1;
        }
    }
}
