; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Modes 4 and 10: OPL2LPT and OPL3LPT. SELIN selects the upper address bank.

opl_addr:       db 0
opl_status:     db 0

opl_dispatch:
        test cl, 4
        jz .rd
        push ax
        push bx
        push dx
        test dl, 1
        jnz .wr_data
        test dl, 2
        jz .low_addr
        mov byte [opl_addr], 0  ; Upper register 04 selects four-operator pairs, not timers.
        mov bx, 0x0501
        call lpt_write_pulse
        jmp .wr_done
.low_addr:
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
        test dl, 1
        jnz .rd_ff
        mov al, [opl_status]
        ret
.rd_ff:
        mov al, 0xFF
        ret
