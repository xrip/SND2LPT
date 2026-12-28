/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_VOXF_WIRE_H
#define SND2LPT_VOXF_WIRE_H

#include "voxf.h"

/* The caller supplies voxf_in, voxf_out, voxf_ticks and VOXF_HZ. */
static int voxf_wait(uint16_t port, uint8_t ack, uint16_t timeout) {
    uint16_t start;
    if ((voxf_in(port + 1) & 0x40u) == ack) return 1;
    start = voxf_ticks();
    do {
        if ((voxf_in(port + 1) & 0x40u) == ack) return 1;
    } while ((uint16_t)(voxf_ticks() - start) < timeout);
    return 0;
}

static int voxf_send(uint16_t port, uint8_t data, unsigned high, uint16_t timeout) {
    voxf_out(port, data);
    voxf_out(port + 2, high ? 0x0Fu : 0x0Bu);
    return voxf_wait(port, high ? 0x40u : 0, timeout);
}

static uint8_t voxf_receive(uint16_t port) {
    uint8_t result = 0;
    unsigned bit, i;
    for (bit = 1; bit <= 128; bit <<= 1) {
        unsigned value = 0;
        voxf_out(port + 2, 0x0F);
        for (i = 0; i < 64; ++i) value = voxf_in(port + 1);
        if (value & 0x40u) result |= (uint8_t)bit;
        voxf_out(port + 2, 0x0B);
        for (i = 0; i < 32; ++i) (void)voxf_in(port + 1);
    }
    return result;
}

/* Even byte counts return INIT to its idle level before the reply. */
static int voxf_wire(uint16_t port, const VoxPacket *p, VoxReply *reply) {
    uint8_t lo = (uint8_t)p->page, hi = (uint8_t)(p->page >> 8);
    uint8_t x = lo ^ hi, sum = lo + hi;
    unsigned i;
    switch (p->command) {
    case VOXF_ENTER:
        voxf_out(port, 0xED);
        voxf_out(port + 2, 0x0E);
        return 1;
    case VOXF_CLEAR:
        voxf_out(port, 0);
        voxf_out(port + 2, 0x0B);
        return 1;
    case VOXF_INFO:
        if (!voxf_wait(port, 0, VOXF_HZ)) return 0;
        for (i = 0; i < 4; ++i) {
            if (!voxf_send(port, (uint8_t)"VOXF"[i], !(i & 1), VOXF_HZ)) return 0;
        }
        for (i = 0; i < 4; ++i) reply->bytes[i] = voxf_receive(port);
        return 1;
    case VOXF_BANK:
    case VOXF_PAGE:
        if (p->shift != 6 && p->shift != 7) return 0;
        if (!voxf_send(port, p->command == VOXF_BANK ? 'B' : 'P', 1, VOXF_HZ) ||
            !voxf_send(port, lo, 0, VOXF_HZ) ||
            !voxf_send(port, hi, 1, VOXF_HZ)) return 0;
        if (p->command == VOXF_BANK) {
            if (!voxf_send(port, x ^ 0xA5u, 0, VOXF_HZ)) return 0;
            break;
        }
        if (!voxf_send(port, 0, 0, VOXF_HZ)) return 0;
        for (i = 0; i < (1u << p->shift); ++i) {
            uint8_t value = p->data[i];
            x ^= value;
            sum += value;
            if (!voxf_send(port, value, !(i & 1), VOXF_HZ)) return 0;
        }
        if (!voxf_send(port, x, 1, VOXF_HZ) ||
            !voxf_send(port, sum, 0, VOXF_HZ)) return 0;
        break;
    case VOXF_GO:
        if (!voxf_send(port, 'G', 1, VOXF_HZ) ||
            !voxf_send(port, 'O', 0, 10u * VOXF_HZ)) return 0;
        break;
    case VOXF_END:
        return 1;
    default:
        return 0;
    }
    reply->bytes[0] = voxf_receive(port);
    return 1;
}

#endif
