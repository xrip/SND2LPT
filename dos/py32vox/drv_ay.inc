; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Mode 9: Covox Sound Master / AY8930 + DAC (base+0..15, SELIN/INIT fall)

ay_index:       db 0
ay_mode:        db 0
ay_regs:        times 32 db 0

ay_dispatch:
        test cl, 4
        jz .rd
        push ax
        push bx
        push dx
        cmp dl, 0
        je .wr_addr
        cmp dl, 1
        je .wr_data
        cmp dl, 2
        je .wr_dac
        cmp dl, 15
        je .wr_dac
        jmp .wr_done
.wr_addr:
        mov [ay_index], al
        mov bx, 0x050D          ; pre PF0=0, SELIN fall
        call lpt_write_pulse
        jmp .wr_done
.wr_data:
        push ax                 ; keep unmasked AL for LPT wire write
        mov bl, [ay_index]
        cmp bl, 15
        ja .wr_send_data
        xor bh, bh
        cmp bl, 13
        je .wr_r13
        mov ah, [ay_mode]
        and ah, 0x0E
        cmp ah, 0x0A
        jne .wr_compat_mask
        test byte [ay_mode], 0x01
        jz .wr_store_reg
        add bx, 16
        jmp .wr_store_reg
.wr_compat_mask:
        cmp bl, 1
        je .mask_0f
        cmp bl, 3
        je .mask_0f
        cmp bl, 5
        je .mask_0f
        cmp bl, 6
        je .mask_1f
        cmp bl, 8
        je .mask_1f
        cmp bl, 9
        je .mask_1f
        cmp bl, 10
        je .mask_1f
        jmp .wr_store_reg
.mask_0f:
        and al, 0x0F
        jmp .wr_store_reg
.mask_1f:
        and al, 0x1F
.wr_store_reg:
        mov [ay_regs + bx], al
        jmp .wr_send_data
.wr_r13:
        push ax
        push cx
        mov ah, [ay_mode]
        and ah, 0x0E
        cmp ah, 0x0A
        sete ch
        mov ah, al
        shr ah, 4
        mov [ay_mode], ah
        and ah, 0x0E
        cmp ah, 0x0A
        sete cl
        cmp ch, cl
        je .r13_store
        push si
        xor si, si
.r13_clr:
        mov byte [ay_regs + si], 0
        mov byte [ay_regs + si + 16], 0
        inc si
        cmp si, 13
        jb .r13_clr
        pop si
.r13_store:
        test cl, cl
        pop cx
        pop ax
        jnz .r13_keep
        and al, 0x0F
.r13_keep:
        mov [ay_regs + 13], al
.wr_send_data:
        pop ax
        mov bx, 0x000C          ; PF0=1, SELIN fall
        call lpt_write_pulse
        jmp .wr_done
.wr_dac:
        mov bx, 0x0501          ; pre PF0=0, INIT fall
        call lpt_write_pulse
.wr_done:
        pop dx
        pop bx
        pop ax
        ret
.rd:
        cmp dl, 1
        je .rd_ay
        cmp dl, 4
        je .rd_ff
        cmp dl, 5
        je .rd_ff
        cmp dl, 14
        je .rd_ff
        xor al, al
        ret
.rd_ff:
        mov al, 0xFF
        ret
.rd_ay:
        push bx
        mov bl, [ay_index]
        cmp bl, 15
        ja .rd_floating
        xor bh, bh
        cmp bl, 13
        je .rd_bank_a
        mov al, [ay_mode]
        and al, 0x0E
        cmp al, 0x0A
        jne .rd_check_io
        test byte [ay_mode], 0x01
        jz .rd_check_io
        mov al, [ay_regs + bx + 16]
        pop bx
        ret
.rd_check_io:
        cmp bl, 14
        je .rd_porta
        cmp bl, 15
        je .rd_portb
.rd_bank_a:
        mov al, [ay_regs + bx]
        pop bx
        ret
.rd_porta:
        mov al, [ay_regs + 14]
        cmp al, 0xFF
        je .rd_done
        test byte [ay_regs + 7], 0x40
        jnz .rd_done
        xor al, al
        jmp .rd_done
.rd_portb:
        mov al, [ay_regs + 15]
        cmp al, 0xFF
        je .rd_done
        test byte [ay_regs + 7], 0x80
        jnz .rd_done
        mov al, 0xF0            ; Sound Master hardware pull-ups on IOB7..IOB4
        jmp .rd_done
.rd_floating:
        mov al, bl
.rd_done:
        pop bx
        ret
