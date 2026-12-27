/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_MPU401_H
#define SND2LPT_MPU401_H

#include <stdint.h>

enum { MPU_READ, MPU_STATUS, MPU_WRITE, MPU_COMMAND, MPU_TICK, MPU_INIT };
enum { MPU_IRQ = 0x100, MPU_TIMER = 0x200 };

typedef struct {
    uint8_t delay, status, length, data[3];
} mpu_event_t;

typedef struct {
    uint32_t phase;
    uint16_t requests, active;
    mpu_event_t track[9]; /* Eight MIDI tracks and the conductor. */
    uint8_t uart, playing, clock, interval, ticks;
    uint8_t tempo, relative, timebase;
    uint8_t tracks, conductor, counters;
    uint8_t parameter, input, position, direct, remaining;
    uint8_t replies[16], head, count;
} mpu401_t;

/* dos/snd2lpt/drv_midi.inc reserves 96 bytes for mpu_state. */
typedef char mpu401_dos_size_check[sizeof(mpu401_t) <= 96 ? 1 : -1];

/* The low byte is the port value. The high bits tell the driver when to
 * request a guest interrupt and when to run the periodic timer. */
uint16_t mpu401_io(mpu401_t *m, uint16_t op, uint16_t value);

/* The driver sends one S2P word. Bit 8 selects the command port. */
void mpu401_send(mpu401_t *m, uint16_t word);

#endif
