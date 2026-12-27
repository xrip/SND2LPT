/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* Host unit tests for win/common/snd2lpt_core.c. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../common/snd2lpt_core.h"

#define MAX_EVENTS 4096

typedef struct {
    s2l_u16 port;
    s2l_u8  val;
} io_ev_t;

typedef struct {
    io_ev_t ev[MAX_EVENTS];
    int     count;
    s2l_u8  data_latch;
    s2l_u8  ctrl_latch;
    s2l_u8  stat_val;
    int     stat_reads;
} mock_bus_t;

static void mock_outb(void *ctx, s2l_u16 port, s2l_u8 val) {
    mock_bus_t *b = (mock_bus_t *)ctx;
    if (b->count < MAX_EVENTS) {
        b->ev[b->count].port = port;
        b->ev[b->count].val  = val;
        b->count++;
    }
    if (port == 0x378) b->data_latch = val;
    if (port == 0x37A) b->ctrl_latch = val;
}

static s2l_u8 mock_inb(void *ctx, s2l_u16 port) {
    mock_bus_t *b = (mock_bus_t *)ctx;
    if (port == 0x379) {
        b->stat_reads++;
        /* Toggle ACK bit 6 on alternating reads so TND handshake finishes quickly. */
        return (b->stat_reads & 1) ? 0x00u : 0x40u;
    }
    if (port == 0x37A) return b->ctrl_latch;
    return 0xFFu;
}

static s2l_u8 g_test_ring[SND2LPT_WAVE_RING_SIZE];

static void reset_bus(mock_bus_t *b, snd2lpt_core_t *c) {
    snd2lpt_io_ops_t ops = { mock_outb, mock_inb, b };
    memset(b, 0, sizeof(*b));
    snd2lpt_core_init(c, &ops, 0x378);
    c->wave.ring = g_test_ring;
}

static void test_pcvx_parity(void) {
    int id;
    for (id = 0; id < (int)SND2LPT_DEV_COUNT; id++) {
        s2l_u8 code = snd2lpt_pcvx_byte((s2l_u8)id);
        int ones = 0, bit;
        assert((code & 0xC0u) == 0xC0u);
        assert(((code >> 1) & 0x1Fu) == (s2l_u8)(id + 2));
        for (bit = 0; bit < 8; bit++) {
            ones += (code >> bit) & 1;
        }
        assert((ones % 2) == 0);
    }
    printf("PASS pcvx parity\n");
}

static void test_switch_sequence(void) {
    mock_bus_t b;
    snd2lpt_core_t c;
    reset_bus(&b, &c);
    snd2lpt_switch_begin(&c, SND2LPT_DEV_OPL2);
    assert(c.switch_phase == 1);
    assert(b.ev[0].port == 0x378 && b.ev[0].val == snd2lpt_pcvx_byte(SND2LPT_DEV_OPL2));
    assert(b.ev[1].port == 0x37A && b.ev[1].val == SND2LPT_CTRL_SEND);
    assert(snd2lpt_switch_step(&c) == 1);
    assert(b.ev[2].port == 0x378 && b.ev[2].val == 0x00);
    assert(b.ev[3].port == 0x37A && b.ev[3].val == SND2LPT_CTRL_CLEAR);
    assert(snd2lpt_switch_step(&c) == 0);
    assert(c.hw_mode == SND2LPT_DEV_OPL2);
    assert(b.ev[4].port == 0x37A && b.ev[4].val == SND2LPT_CTRL_IDLE);
    printf("PASS switch sequence\n");
}

static void test_opl2(void) {
    mock_bus_t b;
    snd2lpt_core_t c;
    reset_bus(&b, &c);
    assert(snd2lpt_io_opl2(&c, 0, 0, 0) == 0x00);
    assert(snd2lpt_io_opl2(&c, 1, 0, 0) == 0xFF);
    snd2lpt_io_opl2(&c, 0, 1, 0x04);
    snd2lpt_io_opl2(&c, 1, 1, 0x01); /* Start timer 1 -> status 0xC0 */
    assert(snd2lpt_io_opl2(&c, 0, 0, 0) == 0xC0);
    snd2lpt_io_opl2(&c, 1, 1, 0x80); /* Reset IRQ -> status 0x00 */
    assert(snd2lpt_io_opl2(&c, 0, 0, 0) == 0x00);
    printf("PASS opl2 dispatcher\n");
}

static void test_tnd(void) {
    mock_bus_t b;
    snd2lpt_core_t c;
    reset_bus(&b, &c);
    snd2lpt_io_tnd(&c, 0, 1, 0x90);
    assert(b.ev[0].val == 0x90);
    assert(b.ev[1].port == 0x37A && b.ev[1].val == 0x08);
    assert(b.ev[2].port == 0x37A && b.ev[2].val == 0x0C);
    assert(b.stat_reads >= 2);
    assert(snd2lpt_io_tnd(&c, 0, 0, 0) == 0xFF);
    printf("PASS tnd dispatcher\n");
}

static void test_cms(void) {
    mock_bus_t b;
    snd2lpt_core_t c;
    reset_bus(&b, &c);
    assert(snd2lpt_io_cms(&c, 4, 0, 0) == 0x7F);
    snd2lpt_io_cms(&c, 6, 1, 0x5A);
    assert(snd2lpt_io_cms(&c, 0x0A, 0, 0) == 0x5A);
    assert(snd2lpt_io_cms(&c, 0x0B, 0, 0) == 0x5A);
    snd2lpt_io_cms(&c, 2, 1, 0x33); /* Chip 1 data: pre 0x07, strobe 0x03 */
    assert(b.ev[1].val == 0x07 && b.ev[2].val == 0x03 && b.ev[3].val == 0x04);
    printf("PASS cms dispatcher\n");
}

static void test_midi(void) {
    mock_bus_t b;
    snd2lpt_core_t c;
    reset_bus(&b, &c);
    assert(snd2lpt_io_midi(&c, 1, 0, 0) == 0x80); /* no ACK pending */
    snd2lpt_io_midi(&c, 1, 1, 0xFF);              /* reset */
    assert(snd2lpt_io_midi(&c, 1, 0, 0) == 0x00); /* ACK pending */
    assert(snd2lpt_io_midi(&c, 0, 0, 0) == 0xFE); /* consume ACK */
    assert(snd2lpt_io_midi(&c, 1, 0, 0) == 0x80);
    snd2lpt_io_midi(&c, 1, 1, 0x3F);              /* UART mode */
    assert(snd2lpt_io_midi(&c, 0, 0, 0) == 0xFE);
    assert(c.mpu.uart == 1);
    assert(snd2lpt_midi_short_len(0x90) == 3);
    assert(snd2lpt_midi_short_len(0xC0) == 2);
    assert(snd2lpt_midi_short_len(0xF8) == 1);
    assert(snd2lpt_midi_short_len(0xF2) == 3);
    printf("PASS midi dispatcher\n");
}

static void test_sid(void) {
    mock_bus_t b;
    snd2lpt_core_t c;
    reset_bus(&b, &c);
    assert(snd2lpt_io_sid_ent(0, 0) == 0xA5);
    snd2lpt_io_sid(&c, 0x04, 1, 0x21);
    assert(snd2lpt_io_sid(&c, 0x04, 0, 0) == 0x21);
    assert(snd2lpt_io_sid(&c, 0x19, 0, 0) == 0xFF);
    snd2lpt_io_sid(&c, 0x0F, 1, 0x10);
    snd2lpt_io_sid(&c, 0x12, 1, 0x21); /* Sawtooth + gate */
    assert(snd2lpt_io_sid(&c, 0x1C, 0, 0) == 0xFF);
    assert(snd2lpt_io_sid(&c, 0x1B, 0, 0) != 0x00);
    printf("PASS sid dispatcher\n");
}

static void test_ay(void) {
    mock_bus_t b;
    snd2lpt_core_t c;
    reset_bus(&b, &c);
    /* Write compat register 1 -> masked to 0x0F */
    snd2lpt_io_ay(&c, 0, 1, 1);
    snd2lpt_io_ay(&c, 1, 1, 0xAB);
    assert(snd2lpt_io_ay(&c, 1, 0, 0) == 0x0B);
    /* Switch to expanded mode via R13 = 0xA0 (bank A) -> clears regs 0..12 */
    snd2lpt_io_ay(&c, 0, 1, 13);
    snd2lpt_io_ay(&c, 1, 1, 0xA0);
    snd2lpt_io_ay(&c, 0, 1, 1);
    assert(snd2lpt_io_ay(&c, 1, 0, 0) == 0x00);
    /* Write unmasked in expanded bank B (R13 = 0xB0) */
    snd2lpt_io_ay(&c, 0, 1, 13);
    snd2lpt_io_ay(&c, 1, 1, 0xB0);
    snd2lpt_io_ay(&c, 0, 1, 1);
    snd2lpt_io_ay(&c, 1, 1, 0xAB);
    assert(snd2lpt_io_ay(&c, 1, 0, 0) == 0xAB);
    /* Sound Master IOB pull-up */
    snd2lpt_io_ay(&c, 0, 1, 13);
    snd2lpt_io_ay(&c, 1, 1, 0x00);
    snd2lpt_io_ay(&c, 0, 1, 15);
    assert(snd2lpt_io_ay(&c, 1, 0, 0) == 0xF0);
    printf("PASS ay dispatcher\n");
}

static void test_wave_resampler(void) {
    mock_bus_t b;
    snd2lpt_core_t c;
    s2l_u8 stereo_pcm[8] = { 10, 240, 20, 230, 30, 220, 40, 210 };
    s2l_u8 l = 0, r = 0;
    reset_bus(&b, &c);
    snd2lpt_wave_open(&c.wave, 8192, 2, 8, 8192);
    c.wave.playing = 1;
    assert(snd2lpt_wave_write(&c.wave, stereo_pcm, 8) == 8);
    assert(snd2lpt_wave_next_frame(&c.wave, &l, &r) == 1);
    assert(l == 10 && r == 240);
    assert(snd2lpt_wave_next_frame(&c.wave, &l, &r) == 1);
    assert(l == 20 && r == 230);
    snd2lpt_wave_tick_stereo(&c);
    /* Verify left (AUTOFEED 0x06->0x04) and right (STROBE 0x05->0x04) latches */
    assert(b.ev[0].port == 0x378 && b.ev[0].val == 30);
    assert(b.ev[1].port == 0x37A && b.ev[1].val == 0x06);
    assert(b.ev[2].port == 0x37A && b.ev[2].val == 0x04);
    assert(b.ev[3].port == 0x378 && b.ev[3].val == 220);
    assert(b.ev[4].port == 0x37A && b.ev[4].val == 0x05);
    assert(b.ev[5].port == 0x37A && b.ev[5].val == 0x04);

    /* 16-bit signed mono test */
    reset_bus(&b, &c);
    {
        s2l_u8 pcm16[4] = { 0x00, 0x7F, 0x00, 0x80 }; /* +32512, -32768 */
        snd2lpt_wave_open(&c.wave, 8192, 1, 16, 8192);
        c.wave.playing = 1;
        assert(snd2lpt_wave_write(&c.wave, pcm16, 4) == 4);
        assert(snd2lpt_wave_next_frame(&c.wave, &l, &r) == 1);
        assert(l == 0xFF && r == 0xFF);
        assert(snd2lpt_wave_next_frame(&c.wave, &l, &r) == 1);
        assert(l == 0x00 && r == 0x00);
    }
    printf("PASS wave resampler\n");
}

/* Feed the actual VxD stimulus and return the levels at the board end of the cable. */
typedef struct {
    unsigned data, control, latched, bit, swap, echo;
    s2l_u8 tags[5];
} pin_bus_t;

static unsigned wired(unsigned in, unsigned swap) {
    unsigned pair = in & swap;
    return pair && pair != swap ? in ^ swap : in;
}

static void pin_out(void *ctx, s2l_u16 port, s2l_u8 value) {
    pin_bus_t *p = ctx;
    if (port == 0x378) {
        if ((value ^ p->data) == 0xFF) ++p->bit;
        p->data = value;
    } else {
        p->control = value ^ 11;
        p->latched = wired(p->data | (p->control << 8), p->swap);
        if (p->latched == 0x5FF) p->echo = 1;
        p->bit = 0;
    }
}

static s2l_u8 pin_in(void *ctx, s2l_u16 port) {
    static const unsigned signal[] = {0x40, 0x80, 0x20, 0x10, 8};
    pin_bus_t *p = ctx;
    unsigned i, status = 0x80;
    assert(port == 0x379);
    if (!p->echo) return 0xFF;
    assert(p->bit >= 1 && p->bit <= 16);
    for (i = 0; i < 5; ++i) {
        unsigned word = p->latched | (p->tags[i] << 12);
        if (p->tags[i] && (word & (1u << (p->bit - 1)))) status ^= signal[i];
    }
    return (s2l_u8)status;
}

static void check_pins(pin_bus_t *bus, unsigned paths, const s2l_u8 *sources) {
    snd2lpt_core_t c;
    snd2lpt_pins_t test = {0};
    snd2lpt_io_ops_t ops = {pin_out, pin_in, bus};
    unsigned i, ticks = 0;
    bus->echo = 0;
    snd2lpt_core_init(&c, &ops, 0x378);
    while (snd2lpt_pin_step(&c, &test)) assert(++ticks < 72);
    assert(test.phase == 0 && test.paths == paths);
    assert(memcmp(test.source, sources, paths) == 0);
    if (!paths) return;
    assert(test.sample[0] == 0 && test.sample[1] == 0xFFF);
    for (i = 0; i < 12; ++i) {
        unsigned seen = wired(1u << i, bus->swap);
        assert(test.sample[2 + i * 2] == seen);
        assert(test.sample[3 + i * 2] == (seen ^ 0xFFF));
    }
}

static void test_pins(void) {
    pin_bus_t bus = { .tags = {10, 3, 5, 6, 9} };
    unsigned i, j;
    check_pins(&bus, 5, (s2l_u8[]){10,11,12,13,15});
    for (i = 0; i < 12; ++i) {
        for (j = 0; j < i; ++j) {
            bus.swap = (1u << i) | (1u << j);
            check_pins(&bus, 5, (s2l_u8[]){10,11,12,13,15});
        }
    }
    bus.swap = 0;
    bus.tags[1] = 5;
    bus.tags[2] = 3;
    check_pins(&bus, 5, (s2l_u8[]){10,12,11,13,15});
    bus.tags[0] = 0;
    check_pins(&bus, 5, (s2l_u8[]){0,12,11,13,15});
    bus = (pin_bus_t){ .tags = {10, 3, 3} };
    check_pins(&bus, 3, (s2l_u8[]){10,11,11});
    bus = (pin_bus_t){ .tags = {12} };
    check_pins(&bus, 1, (s2l_u8[]){10});
    bus = (pin_bus_t){0};
    check_pins(&bus, 0, (s2l_u8[]){0});
    puts("PASS Windows DB25 test, 66 crossed inputs, return paths and no reply");
}

int main(void) {
    test_pins();
    test_pcvx_parity();
    test_switch_sequence();
    test_opl2();
    test_tnd();
    test_cms();
    test_midi();
    test_sid();
    test_ay();
    test_wave_resampler();
    printf("ALL WIN CORE TESTS PASSED\n");
    return 0;
}
