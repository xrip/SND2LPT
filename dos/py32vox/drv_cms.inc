; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Mode 6: CMSLPT / Game Blaster (base+0..15, INIT fall + detection latch)

cms_detect:     db 0

cms_ctrl_tbl:
        dw 0x0D09               ; +0: Chip 0 data (PF0=0, /CS1=0)
        dw 0x0C08               ; +1: Chip 0 addr (PF0=1, /CS1=0)
        dw 0x0703               ; +2: Chip 1 data (PF0=0, /CS2=0)
        dw 0x0602               ; +3: Chip 1 addr (PF0=1, /CS2=0)

cms_dispatch:
        test cl, 4
        jz .rd
        cmp dl, 3
        jbe .wr_chip
        cmp dl, 6
        je .wr_det
        cmp dl, 7
        je .wr_det
        ret
.wr_det:
        mov [cms_detect], al
        ret
.wr_chip:
        push ax
        push bx
        push dx
        xor dh, dh
        mov bx, dx
        shl bx, 1
        mov bx, [cms_ctrl_tbl + bx]
        call lpt_write_pulse
        pop dx
        pop bx
        pop ax
        ret
.rd:
        cmp dl, 4
        je .rd_7f
        cmp dl, 0x0A
        je .rd_det
        cmp dl, 0x0B
        je .rd_det
        mov al, 0xFF
        ret
.rd_7f:
        mov al, 0x7F
        ret
.rd_det:
        mov al, [cms_detect]
        ret
