; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Mode 4: OPL2LPT / AdLib (base+0..1, INIT fall, PF0=0 addr / PF0=1 data)

opl_addr:       db 0
opl_status:     db 0

opl2_dispatch:
        test cl, 4
        jz .rd
        push ax
        push bx
        push dx
        test dl, dl
        jnz .wr_data
        mov [opl_addr], al
        mov bx, 0x0D09          ; pre 0x0D (PF0=0), fall 0x09 (INIT=0), idle 0x04
        call lpt_write_pulse
        jmp .wr_done
.wr_data:
        cmp byte [opl_addr], 0x04
        jne .send_data
        ; Emulate AdLib Timer 1 / Timer 2 status flags for game card detection
        test al, 0x80
        jz .chk_timers
        mov byte [opl_status], 0
        jmp .send_data
.chk_timers:
        test al, 0x01
        jz .chk_t2
        test al, 0x40
        jnz .chk_t2
        or byte [opl_status], 0xC0
.chk_t2:
        test al, 0x02
        jz .send_data
        test al, 0x20
        jnz .send_data
        or byte [opl_status], 0xA0
.send_data:
        mov bx, 0x0C08          ; pre 0x0C (PF0=1), fall 0x08 (INIT=0), idle 0x04
        call lpt_write_pulse
.wr_done:
        pop dx
        pop bx
        pop ax
        ret
.rd:
        test dl, dl
        jnz .rd_ff
        mov al, [opl_status]
        ret
.rd_ff:
        mov al, 0xFF
        ret
