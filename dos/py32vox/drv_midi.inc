; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Mode 7: DreamBlaster S2P / MPU-401 UART (base+0..1, INIT rise)

mpu_uart:       db 0
mpu_ack:        db 0

midi_dispatch:
        test cl, 4
        jz .rd
        push ax
        push bx
        push dx
        test dl, dl
        jnz .wr_cmd
        mov bl, 0x01            ; MIDI data: INIT rises with PF0=0 (0x01 -> 0x05)
        jmp .send_pulse
.wr_cmd:
        cmp al, 0xFF
        jne .chk_uart
        mov byte [mpu_uart], 0
        mov byte [mpu_ack], 1
        jmp .send_cmd
.chk_uart:
        cmp al, 0x3F
        jne .chk_other
        mov byte [mpu_uart], 1
        mov byte [mpu_ack], 1
        jmp .send_cmd
.chk_other:
        cmp byte [mpu_uart], 0
        jne .wr_done
        mov byte [mpu_ack], 1   ; ACK probe commands in command mode
        jmp .wr_done
.send_cmd:
        mov bl, 0x00            ; MPU command: INIT rises with PF0=1 (0x00 -> 0x04)
.send_pulse:
        mov dx, [cfg_lpt_port]
        out dx, al
        add dx, 2
        mov al, bl
        out dx, al
        in al, dx
        mov al, bl
        or al, 0x04             ; raise INIT
        out dx, al
.wr_done:
        pop dx
        pop bx
        pop ax
        ret
.rd:
        test dl, dl
        jnz .rd_stat
        cmp byte [mpu_ack], 0
        je .rd_zero
        mov byte [mpu_ack], 0
        mov al, 0xFE
        ret
.rd_zero:
        xor al, al
        ret
.rd_stat:
        ; Bit 6 = 0 (write ready), Bit 7 = 0 if ACK pending else 1
        xor al, al
        cmp byte [mpu_ack], 0
        jne .stat_ret
        mov al, 0x80
.stat_ret:
        ret
