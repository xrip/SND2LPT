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

/* CH32 has only ACK. The host addresses each bit on D0..D4 and reads
 * it again with D5 high to check the inverse. STROBE ends the query. */
static inline void lpt_reply(uint32_t features) {
    uint32_t last = 0, idle = 0;
    while (lpt_read_strobe() && ++idle < 65536u) {
        uint32_t index = lpt_read_data();
        if (index != last) {
            last = index;
            idle = 0;
        }
        lpt_set_ack(((features >> (index & 31u)) ^ (index >> 5)) & 1u);
    }
}

#endif
