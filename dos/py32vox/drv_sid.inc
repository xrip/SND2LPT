; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Mode 8: Innovation SSI-2001 / MOS 6581 SID (base+0..31, SELIN fall)

sid_last_bus:   db 0
sid_v3_flo:     db 0
sid_v3_fhi:     db 0
sid_v3_ctrl:    db 0
sid_osc3:       db 0x37

sid_dispatch:
        test cl, 4
        jz .rd
        push ax
        push bx
        push dx
        cmp dl, 0x18
        ja .wr_done
        mov [sid_last_bus], al
        cmp dl, 0x0E
        jne .chk_fhi
        mov [sid_v3_flo], al
        jmp .send
.chk_fhi:
        cmp dl, 0x0F
        jne .chk_ctrl
        mov [sid_v3_fhi], al
        jmp .send
.chk_ctrl:
        cmp dl, 0x12
        jne .send
        mov [sid_v3_ctrl], al
.send:
        push ax
        mov al, dl
        mov bx, 0x050D          ; pre PF0=0, SELIN fall
        call lpt_write_pulse
        pop ax
        mov bx, 0x000C          ; PF0=1, SELIN fall
        call lpt_write_pulse
.wr_done:
        pop dx
        pop bx
        pop ax
        ret
.rd:
        cmp dl, 0x19
        jb .rd_bus
        cmp dl, 0x1A
        jbe .rd_ff
        cmp dl, 0x1B
        je .rd_osc3
        cmp dl, 0x1C
        je .rd_env3
        xor al, al
        ret
.rd_bus:
        mov al, [sid_last_bus]
        ret
.rd_ff:
        mov al, 0xFF
        ret
.rd_osc3:
        mov al, [sid_v3_ctrl]
        test al, 0x08
        jnz .rd_zero
        test al, 0xF0
        jz .rd_zero
        mov ah, [sid_v3_flo]
        or ah, [sid_v3_fhi]
        jz .rd_zero
        mov ah, [sid_v3_fhi]
        or ah, 0x0D
        mov al, [sid_osc3]
        add al, ah
        test byte [sid_v3_ctrl], 0x80
        jz .osc_store
        rol al, 1
        xor al, 0x5A
.osc_store:
        mov [sid_osc3], al
        ret
.rd_env3:
        test byte [sid_v3_ctrl], 0x01
        jz .rd_zero
        mov al, 0xFF
        ret
.rd_zero:
        xor al, al
        ret
