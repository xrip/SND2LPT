/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../common/mpu401.h"

static mpu401_t m;
static uint16_t words[17000], flags;
static unsigned count;

void mpu401_send(mpu401_t *port, uint16_t word) {
    assert(port == &m && word < 512);
    assert(count < sizeof(words) / sizeof(words[0]));
    words[count++] = word;
}

static uint8_t access_port(uint16_t op, uint16_t value) {
    uint16_t result = mpu401_io(&m, op, value);
    flags = result & 0xFF00;
    return (uint8_t)result;
}

static void init(void) {
    count = 0;
    access_port(MPU_INIT, 0);
    assert(!flags && access_port(MPU_STATUS, 0) == 0x80);
}

static void expect(uint8_t byte) {
    assert(access_port(MPU_STATUS, 0) == 0);
    assert(access_port(MPU_READ, 0) == byte);
}

static void command(uint8_t cmd) {
    access_port(MPU_COMMAND, cmd);
    expect(0xFE);
}

static void data(uint8_t b) {
    access_port(MPU_WRITE, b);
}

static void tick(unsigned n) {
    while (n--) access_port(MPU_TICK, 1000);
}

static void test_uart(void) {
    init();
    command(0xFF);
    command(0x3F);
    access_port(MPU_COMMAND, 0xAC);
    assert(!flags && access_port(MPU_STATUS, 0) == 0x80);
    data(0x91); data(60); data(0xF8); data(100);
    assert(count == 6 && words[0] == 0x1FF && words[1] == 0x13F);
    assert(words[2] == 0x91 && words[3] == 60 && words[4] == 0xF8 && words[5] == 100);
    command(0xFF);
    command(0xAC); expect(0x15);
    command(0xAD); expect(1);
    command(0xAB); expect(0);
    command(0xAF); expect(100);
    assert(!flags && count == 7);
}

static void test_direct(void) {
    unsigned i;
    init();
    command(0xD2); data(0xC1); data(5);
    command(0xD2); data(11);
    assert(count == 4 && words[2] == 0xC1 && words[3] == 11);
    command(0xD5); data(0x95); data(60); data(100);
    command(0xD5); data(60); data(0);
    assert(count == 10 && words[7] == 0x95 && words[8] == 60 && words[9] == 0);
    count = 0;
    command(0xDF); data(0xF0);
    for (i = 0; i < 16392; ++i) data(i & 127);
    data(0xF7);
    assert(count == 16394 && words[0] == 0xF0 && words[count - 1] == 0xF7);
    for (i = 0; i < 16392; ++i) assert(words[i + 1] == (i & 127));
    command(0xDF); data(0xF2); data(1); data(2);
    assert(words[count - 3] == 0xF2 && words[count - 1] == 2);
    command(0xDF); data(0xF8);
    command(0xEC); data(1);
    command(8); tick(5); expect(0xF0);
}

static void test_tracks(void) {
    init();
    command(0xEC); data(3);
    command(0xB8); command(8);
    assert(flags == MPU_TIMER);
    tick(4); assert(flags == MPU_TIMER);
    tick(1); assert(flags == (MPU_TIMER | MPU_IRQ));
    expect(0xF0);
    data(2); data(0x91); data(64); data(105);
    expect(0xF1);
    data(0); data(0xC2); data(15);
    assert(count == 2 && words[0] == 0xC2 && words[1] == 15);
    expect(0xF1);
    data(1); data(0xFC);
    command(0xA0); expect(2);
    command(0xED); data(0);
    command(0xA0);
    assert(access_port(MPU_STATUS, 0) == 0x80);
    command(0xED); data(0xFF);
    tick(9); assert(flags == MPU_TIMER && count == 2);
    tick(1);
    assert(count == 5 && words[2] == 0x91 && words[3] == 64 && words[4] == 105);
    expect(0xF0);
    data(0); data(64); data(0);
    assert(count == 8 && words[5] == 0x91 && words[6] == 64 && words[7] == 0);
    expect(0xF0); data(0xF8);
    tick(1199); assert(flags == MPU_TIMER);
    tick(1); expect(0xF0);
    data(0); data(0xFC);
    assert(flags == MPU_IRQ);
    expect(0xFC);
    assert(!flags);
}

static void test_conductor(void) {
    init();
    command(0x8F);
    command(0xB8);
    command(8);
    tick(5);
    expect(0xF9); data(1); data(0xE0); data(50);
    assert(!count);
    tick(5); expect(0xF9);
    data(1); data(0xFC);
    command(0xAF); expect(50);
    tick(9); assert(flags == MPU_TIMER);
    tick(1); expect(0xFC);
    assert(!flags && !count);
}

static void test_clock(unsigned hz) {
    unsigned n, received = 0;
    init();
    command(0xC4);
    command(0xE0); data(120);
    command(0xE1); data(32);
    command(0xE7); data(4);
    command(0x95);
    for (n = 0; n < hz; ++n) {
        if (n == hz / 2) command(0xB1);
        access_port(MPU_TICK, (uint16_t)hz);
        if (flags & MPU_IRQ) { expect(0xFD); ++received; }
    }
    assert(received == 144);
    command(0x94);
    assert(!flags && !count);
}

int main(void) {
    test_uart();
    test_direct();
    test_tracks();
    test_conductor();
    test_clock(1000);
    test_clock(1024);
    puts("PASS MPU-401 UART, SysEx, direct output, timed tracks, conductor and both timer rates");
    return 0;
}
