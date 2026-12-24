; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Mode 5: TNDLPT / Tandy 3-Voice (base+0, INIT rise with PF0=1, ACK handshake)

tnd_dispatch:
        test cl, 4
        jz .rd
        push ax
        push cx
        push dx
        mov dx, [cfg_lpt_port]
        out dx, al
        add dx, 2
        mov al, 0x08            ; INIT=0, STROBE=1
        out dx, al
        in al, dx
        mov al, 0x0C            ; INIT=1 (rising edge), STROBE=1
        out dx, al
        dec dx                  ; LPT+1 status (bit 6 = ACK)
        mov cx, 64
.w_lo:
        in al, dx
        test al, 0x40
        jz .ack_lo
        loop .w_lo
.ack_lo:
        mov cx, 200
.w_hi:
        in al, dx
        test al, 0x40
        jnz .done
        loop .w_hi
.done:
        pop dx
        pop cx
        pop ax
        ret
.rd:
        mov al, 0xFF
        ret
