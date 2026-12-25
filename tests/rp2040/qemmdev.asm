; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Resident DOS device EMMQXXX0 for JEMM386 with QPIEMU, which has the QEMM API but not the QEMM device.

HANDLE  equ 0xF7

        org 0x100
        jmp install

old_int21       dd 0
qpi_entry       dd 0
device_name     db 'EMMQXXX0', 0

int21:
        cmp ah, 0x3D
        je .open
        cmp bx, HANDLE
        jne .chain
        cmp ax, 0x4402
        je .read
        cmp ah, 0x3E
        je .success
.chain:
        jmp far [cs:old_int21]

.open:
        push cx
        push si
        push di
        push es
        push cs
        pop es
        mov si, dx
        mov di, device_name
        mov cx, 9
        cld
        repe cmpsb
        pop es
        pop di
        pop si
        pop cx
        jne .chain
        mov ax, HANDLE
        jmp .success

.read:
        push bx
        mov bx, dx
        push dword [cs:qpi_entry]
        pop dword [bx]
        pop bx
        mov ax, 4

.success:
        push bp
        mov bp, sp
        and byte [bp + 6], 0xFE         ; Clear CF in the caller's flags.
        pop bp
        iret

install:
        mov ax, 0x1684                  ; Get the QPIEMU entry point.
        mov bx, 0x4354
        int 0x2F
        mov [qpi_entry], di
        mov [qpi_entry + 2], es
        mov ax, 0x3521
        int 0x21
        mov [old_int21], bx
        mov [old_int21 + 2], es
        mov ax, 0x2521
        mov dx, int21
        int 0x21
        mov dx, install
        int 0x27
