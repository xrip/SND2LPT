/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_VOXF_H
#define SND2LPT_VOXF_H

#include <stdint.h>

enum { VOXF_PY32 = 0x32, VOXF_CH32 = 0x33, VOXF_RP2040 = 0x40, VOXF_BANKS = 0x80 };
enum { VOXF_OK = 0x5A, VOXF_CHECKSUM = 0xE1, VOXF_VERIFY = 0xE2, VOXF_RANGE = 0xE3, VOXF_CAPACITY = 0xE4 };

/* Each call to the VxD transfers at most one page. The host owns the file. */
enum { VOXF_ENTER, VOXF_CLEAR, VOXF_INFO, VOXF_PAGE, VOXF_BANK, VOXF_GO, VOXF_END };

typedef struct {
    uint8_t command, shift;
    uint16_t page;
    uint8_t data[128];
} VoxPacket;

typedef struct {
    uint8_t bytes[4];
} VoxReply;

/* DOS and the Windows tray supply these operations. */
int voxf_rewind(void);
int voxf_read(void *data, uint16_t count);
void voxf_delay(void);
void voxf_progress(uint8_t chip, uint16_t page, uint16_t total);
int voxf_exchange(const VoxPacket *request, VoxReply *reply);

/* A null result means the loader confirmed the restart. */
const char *voxf_flash(uint32_t file_size);

#endif
