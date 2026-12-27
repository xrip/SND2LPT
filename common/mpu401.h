/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_MPU401_H
#define SND2LPT_MPU401_H

#include <stddef.h>
#include <stdint.h>

enum { MPU_READ, MPU_STATUS, MPU_WRITE, MPU_COMMAND, MPU_TICK, MPU_INIT };
enum { MPU_IRQ = 0x100, MPU_TIMER = 0x200 };

typedef struct {
    uint8_t delay, status, length, data[3];
} mpu_event_t;

typedef struct {
    uint32_t phase, step;
    uint16_t requests, active;
    uint8_t uart, count; /* Fixed offsets 12 and 13 for dos/snd2lpt/drv_midi.inc. */
    mpu_event_t track[9]; /* Eight MIDI tracks and the conductor. */
    uint8_t playing, clock, interval, ticks;
    uint8_t tempo, relative, timebase;
    uint8_t tracks, conductor, counters;
    uint8_t parameter, input, position, direct, remaining;
    uint8_t replies[16], head;
} mpu401_t;

/* dos/snd2lpt/drv_midi.inc reserves 100 bytes for mpu_state and reads uart/count directly. */
typedef char mpu401_dos_size_check[sizeof(mpu401_t) <= 100 ? 1 : -1];
typedef char mpu401_uart_off_check[offsetof(mpu401_t, uart) == 12 ? 1 : -1];
typedef char mpu401_count_off_check[offsetof(mpu401_t, count) == 13 ? 1 : -1];

/* The low byte is the port value. The high bits tell the driver when to
 * request a guest interrupt and when to run the periodic timer. */
uint16_t mpu401_io(mpu401_t *m, uint16_t op, uint16_t value);

/* The driver sends one S2P word. Bit 8 selects the command port. */
void mpu401_send(mpu401_t *m, uint16_t word);

#endif
