/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#include <conio.h>
#include "../common/voxf.h"

#define voxf_in inp
#define voxf_out outp
#define voxf_ticks() (*(const volatile uint16_t __far *)0x46CUL)
#define VOXF_HZ 19u
#include "../common/voxf_wire.h"

static uint16_t handle, port;

static uint16_t read_file(uint16_t file, void *data, uint16_t count);
#pragma aux read_file = "mov ah,3fh" "int 21h" "jnc ok" "xor ax,ax" "ok:" \
    parm [bx] [dx] [cx] value [ax]

static uint16_t seek_start(uint16_t file);
#pragma aux seek_start = "mov ax,4200h" "xor cx,cx" "xor dx,dx" "int 21h" "sbb ax,ax" \
    parm [bx] value [ax] modify [cx dx]

int voxf_read(void *data, uint16_t count) {
    return read_file(handle, data, count) == count;
}

int voxf_rewind(void) {
    return seek_start(handle) == 0;
}

int voxf_exchange(const VoxPacket *p, VoxReply *reply) {
    return voxf_wire(port, p, reply);
}

const char *dos_flash(uint32_t size, uint16_t file, uint16_t lpt) {
    handle = file;
    port = lpt;
    return voxf_flash(size);
}
