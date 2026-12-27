/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_LPT_REPLY_H
#define SND2LPT_LPT_REPLY_H

#include "features.h"

static inline int lpt_feature_request(uint8_t data) {
    return (data | 1u) == S2L_QUERY;
}

/* Accept 0xFF even if one data input stays low. The one-bit variants
 * have odd parity, so none can select a PCVX mode. */
static inline int lpt_echo_request(uint8_t data) {
    unsigned low = data ^ 0xFFu;
    return (low & (low - 1u)) == 0;
}

/* On the inverse pass D6 selects the next bit. A crossed address
 * line would otherwise return the same wrong bit on both passes. */
static inline void lpt_reply(uint32_t features) {
    uint32_t last = 0, idle = 0;
    while (lpt_read_strobe() && ++idle < 65536u) {
        uint32_t index = lpt_read_data();
        unsigned inverse = (index & S2L_INVERT) != 0;
        if (index != last) {
            last = index;
            idle = 0;
        }
        lpt_set_ack(((features >> ((index + inverse) & 31u)) ^ inverse) & 1u);
    }
}

#endif
