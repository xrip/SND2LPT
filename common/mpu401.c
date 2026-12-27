/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* MPU-401 playback for DOS port traps and Windows DOS sessions.
 * Protocol reference: https://github.com/pdewacht/softmpu/blob/master/SRC/MPU401.C */
#include "mpu401.h"

enum {
    CONDUCTOR = 8, SYSTEM = 9, NONE = 255,
    REQUEST_COMMAND = 1u << 9, END = 1u << 12, CLOCK = 1u << 13,
    ACK = 0xFE
};

#if defined(__WATCOMC__) && defined(__I86__)
/* Keep the full result of MUL without linking a 32-bit runtime helper. */
static uint32_t product(uint16_t a, uint16_t b);
#pragma aux product = "mul dx" parm [ax] [dx] value [dx ax]
#else
static uint32_t product(uint16_t a, uint16_t b) { return (uint32_t)a * b; }
#endif

static void update_step(mpu401_t *m) {
    m->step = product((uint16_t)m->tempo * m->timebase, m->relative);
}

static void reset(mpu401_t *m) {
    unsigned i;
    /* The DOS trap can have different stack and data selectors. */
    for (i = 0; i < sizeof(*m); ++i) ((uint8_t *)m)[i] = 0;
    m->input = m->direct = NONE;
    m->tempo = 100;
    m->relative = 64;
    m->timebase = 120;
    m->interval = 60;
    m->counters = 0xFF;
    update_step(m);
}

static void reply(mpu401_t *m, uint8_t byte) {
    if (m->count == sizeof(m->replies)) return;
    m->replies[(m->head + m->count) & 15] = byte;
    ++m->count;
}

static int ready(const mpu401_t *m) {
    return m->count || (m->requests && m->input == NONE && !m->parameter && m->direct == NONE);
}

static uint8_t read_data(mpu401_t *m) {
    unsigned i;
    if (m->count) {
        uint8_t value = m->replies[m->head];
        m->head = (m->head + 1) & 15;
        --m->count;
        return value;
    }
    if (!ready(m)) return 0;
    for (i = 0; !(m->requests & (1u << i)); ++i) {}
    m->requests &= ~(1u << i);
    if (i < 8 || i == 9) {
        m->input = i == 9 ? CONDUCTOR : (uint8_t)i;
        m->position = 0;
    }
    return (uint8_t)(0xF0 + i);
}

static void parameter(mpu401_t *m, uint8_t cmd, uint8_t data) {
    switch (cmd) {
    case 0xE0: m->tempo = data; update_step(m); break;
    case 0xE1: m->relative = data; update_step(m); break;
    case 0xE7: m->interval = data < 4 ? 1 : data >> 2; break;
    case 0xEC: m->tracks = data; break;
    case 0xED: m->counters = data; break;
    /* The other parameter commands include MIDI input filters.
     * The parallel connection has no MIDI input. */
    }
}

static void silence(mpu401_t *m) {
    unsigned channel;
    for (channel = 0; channel < 16; ++channel) {
        mpu401_send(m, 0xB0 + channel);
        mpu401_send(m, 123);
        mpu401_send(m, 0);
    }
}

static void clear_tracks(mpu401_t *m) {
    unsigned i;
    for (i = 0; i < 9; ++i) {
        m->track[i].delay = 0;
        m->track[i].length = 0;
        m->track[i].status = 0;
    }
    m->active = m->tracks | (m->conductor ? REQUEST_COMMAND : 0);
    m->requests = 0;
    m->input = NONE;
}

static void command(mpu401_t *m, uint8_t cmd, int host) {
    if (cmd == 0xFF || cmd == 0x3F) {
        reset(m);
        m->uart = cmd == 0x3F;
        mpu401_send(m, 0x100 | cmd);
        if (host) reply(m, ACK);
        return;
    }
    if (m->uart) return;
    if (cmd < 0x30) {
        switch (cmd & 3) {
        case 1: mpu401_send(m, 0xFC); break;
        case 2: mpu401_send(m, 0xFA); break;
        case 3: mpu401_send(m, 0xFB); break;
        }
        if ((cmd & 12) == 4) {
            m->playing = 0;
            m->requests &= CLOCK;
            m->input = NONE;
            silence(m);
        } else if ((cmd & 12) == 8) {
            if (!m->active) clear_tracks(m);
            m->playing = 1;
            m->phase = 0;
        }
    } else if (cmd >= 0xA0 && cmd <= 0xA7) {
        if (host) {
            reply(m, ACK);
            if (m->counters & (1u << (cmd & 7))) reply(m, m->track[cmd & 7].delay);
        }
        return;
    } else if ((cmd >= 0xD0 && cmd <= 0xD7) || cmd == 0xDF) {
        m->direct = cmd == 0xDF ? SYSTEM : cmd & 7;
        m->remaining = 0;
    } else if (cmd >= 0xC2 && cmd <= 0xC8) {
        m->timebase = (cmd & 15) * 24;
        update_step(m);
    } else if ((cmd & 0xF0) == 0xE0) {
        m->parameter = cmd;
    } else {
        switch (cmd) {
        case 0x8E: case 0x8F: m->conductor = cmd & 1; break;
        case 0x94: case 0x95:
            m->clock = cmd & 1;
            m->ticks = 0;
            m->requests &= ~CLOCK;
            break;
        case 0xAB: case 0xAC: case 0xAD: case 0xAF:
            if (host) {
                reply(m, ACK);
                reply(m, cmd == 0xAC ? 0x15 : cmd == 0xAD ? 1 : cmd == 0xAF ? m->tempo : 0);
            }
            return;
        case 0xB1: m->relative = 64; update_step(m); break;
        case 0xB8: case 0xB9:
            if (m->playing) silence(m);
            clear_tracks(m);
            break;
        }
    }
    if (host) reply(m, ACK);
}

static unsigned message_length(uint8_t status) {
    return (status & 0xE0) == 0xC0 ? 2 : 3;
}

static void direct(mpu401_t *m, uint8_t data) {
    if (data >= 0xF8) {
        mpu401_send(m, data);
        if (m->direct == SYSTEM && !m->remaining) m->direct = NONE;
        return;
    }
    if (m->direct == SYSTEM) {
        if (!m->remaining) {
            if (data == 0xF0) m->remaining = NONE;
            else if (data == 0xF2) m->remaining = 3;
            else m->remaining = data == 0xF1 || data == 0xF3 ? 2 : 1;
        }
        if (data == 0xF7) m->remaining = 1;
    } else if (!m->remaining) {
        mpu_event_t *t = &m->track[m->direct];
        if (data >= 0xF0 || (data < 0x80 && !t->status)) {
            m->direct = NONE;
            return;
        }
        if (data >= 0x80) t->status = data;
        else mpu401_send(m, t->status);
        m->remaining = (uint8_t)(message_length(t->status) - (data < 0x80));
    }
    mpu401_send(m, data);
    if (m->remaining != NONE && --m->remaining == 0) m->direct = NONE;
}

static void play(mpu401_t *m, unsigned index) {
    mpu_event_t *t = &m->track[index];
    uint16_t bit = index == CONDUCTOR ? REQUEST_COMMAND : 1u << index;
    uint8_t cmd = t->data[0];
    unsigned i;
    if (t->length && cmd == 0xFC) {
        m->active &= ~bit;
        if (!m->active) {
            m->playing = 0;
            m->requests |= END;
        }
    } else if (t->length && cmd != 0xF8 && cmd != 0xF9) {
        if (index == CONDUCTOR) {
            command(m, cmd, 0);
            if (m->parameter) {
                parameter(m, m->parameter, t->data[1]);
                m->parameter = 0;
            }
        } else if (cmd < 0xF0) {
            for (i = 0; i < t->length; ++i) mpu401_send(m, t->data[i]);
        }
    }
    t->length = 0;
    if (m->playing && (m->active & bit)) m->requests |= bit;
}

static void track_data(mpu401_t *m, uint8_t data) {
    unsigned index = m->input;
    mpu_event_t *t = &m->track[index];
    if (!m->position) {
        t->length = 0;
        if (data < 0xF0) {
            t->delay = data;
            m->position = 1;
            return;
        }
        t->delay = data == 0xF8 ? 240 : 0;
        if (data == 0xFC) {
            t->data[0] = data;
            t->length = 1;
        }
    } else {
        if (m->position == 1) {
            if (index == CONDUCTOR) {
                t->length = (data & 0xF0) == 0xE0 ? 2 : 1;
            } else if (data >= 0xF0) {
                t->length = 1;
            } else {
                if (data >= 0x80) t->status = data;
                else if (!t->status) {
                    m->input = NONE;
                    m->requests |= 1u << index;
                    return;
                } else {
                    t->data[0] = t->status;
                    ++m->position;
                }
                t->length = (uint8_t)message_length(t->status);
            }
        }
        t->data[m->position - 1] = data;
        if (++m->position <= t->length) return;
    }
    m->input = NONE;
    if (!t->delay) play(m, index);
}

static void write_data(mpu401_t *m, uint8_t value) {
    if (m->parameter) {
        parameter(m, m->parameter, value);
        m->parameter = 0;
    } else if (m->direct != NONE) direct(m, value);
    else if (m->input != NONE) track_data(m, value);
    else mpu401_send(m, value);
}

static void step(mpu401_t *m) {
    unsigned i;
    if (m->playing && m->input == NONE && m->direct == NONE && !m->parameter) {
        for (i = 0; i < 9; ++i) {
            uint16_t bit = i == CONDUCTOR ? REQUEST_COMMAND : 1u << i;
            if (!(m->active & bit) || (m->requests & bit)) continue;
            if (m->track[i].delay && --m->track[i].delay) continue;
            play(m, i);
        }
    }
    if (m->clock && ++m->ticks >= m->interval) {
        m->ticks = 0;
        m->requests |= CLOCK;
    }
}

static void tick(mpu401_t *m, uint16_t hz) {
    uint32_t period;
    if (!hz || (!m->playing && !m->clock)) return;
    /* Relative tempo 0x40 is unity. Preserve fractional ticks across interrupts. */
    period = product(hz, 60u * 64u);
    m->phase += m->step;
    while (m->phase >= period) {
        m->phase -= period;
        step(m);
    }
}

uint16_t mpu401_io(mpu401_t *m, uint16_t op, uint16_t value) {
    uint16_t result = 0xFF;
    switch (op) {
    case MPU_READ: result = read_data(m); break;
    case MPU_STATUS: result = ready(m) ? 0 : 0x80; break;
    case MPU_WRITE: write_data(m, (uint8_t)value); break;
    case MPU_COMMAND: command(m, (uint8_t)value, 1); break;
    case MPU_TICK: tick(m, value); break;
    case MPU_INIT: reset(m); break;
    }
    if (!m->uart && ready(m)) result |= MPU_IRQ;
    if (m->playing || m->clock) result |= MPU_TIMER;
    return result;
}
