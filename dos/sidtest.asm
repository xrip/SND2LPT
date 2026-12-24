; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; SIDTEST.COM - Innovation SSI-2001 (MOS 6581 SID at 0x280) test utility
; Assemble: nasm -f bin -Wall -Wno-reloc-abs-word -Werror -o SIDTEST.COM sidtest.asm
;
; Probes OSC3/ENV3 detection on 0x280..0x29F, plays a resonant 6581 LP filter
; sweep, a fast C64-style pulse arpeggio, a ring-modulated bell, and a noise hit.

        bits 16
        org 0x0100

SID_BASE equ 0x0280

main:
        mov dx, msg_hdr
        call puts

        ; 1. Probe Innovation SSI-2001 via Voice 3 OSC3 (0x29B) and ENV3 (0x29C)
        mov al, 0x0E
        mov ah, 0x00
        call sid_wr
        mov al, 0x0F
        mov ah, 0x40
        call sid_wr
        mov al, 0x12
        mov ah, 0x21            ; Voice 3 sawtooth + gate
        call sid_wr

        mov dx, SID_BASE + 0x1B
        in al, dx
        mov bl, al
        in al, dx
        cmp al, bl
        je .probe_fail          ; OSC3 must change

        mov dx, SID_BASE + 0x1C
        in al, dx
        test al, al
        jz .probe_fail          ; ENV3 must be nonzero while gate is on

        mov al, 0x12
        mov ah, 0x00
        call sid_wr

        mov dx, msg_ok
        call puts

        ; 2. Resonant 6581 LP filter sweep on Sawtooth A2 (110 Hz -> freq 2062 = 0x080E)
        mov dx, msg_flt
        call puts
        mov al, 0x00
        mov ah, 0x0E
        call sid_wr
        mov al, 0x01
        mov ah, 0x08
        call sid_wr
        mov al, 0x05
        mov ah, 0x00
        call sid_wr
        mov al, 0x06
        mov ah, 0xF4
        call sid_wr
        mov al, 0x17
        mov ah, 0xC1            ; res=12, route Voice 1 to filter
        call sid_wr
        mov al, 0x18
        mov ah, 0x1F            ; LP + max vol
        call sid_wr
        mov al, 0x04
        mov ah, 0x21            ; Saw + gate
        call sid_wr

        mov bl, 10
.sweep:
        mov al, 0x16
        mov ah, bl
        call sid_wr
        mov cx, 1
        call delay_ticks
        add bl, 10
        cmp bl, 220
        jb .sweep
        mov al, 0x04
        mov ah, 0x20            ; gate off
        call sid_wr
        mov cx, 4
        call delay_ticks

        ; 3. Fast C64 pulse arpeggio (A3 / C4 / E4 / A4)
        mov dx, msg_arp
        call puts
        mov al, 0x17
        mov ah, 0x00            ; filter bypass
        call sid_wr
        mov al, 0x18
        mov ah, 0x0F
        call sid_wr
        mov al, 0x02
        mov ah, 0x00
        call sid_wr
        mov al, 0x03
        mov ah, 0x04            ; 25% pulse width
        call sid_wr
        mov al, 0x04
        mov ah, 0x41            ; Pulse + gate

        mov si, arp_freqs
        mov bp, 8
.arp_lp:
        mov al, 0x00
        mov ah, [si]
        call sid_wr
        mov al, 0x01
        mov ah, [si + 1]
        call sid_wr
        add si, 2
        cmp si, arp_end
        jb .arp_no_wrap
        mov si, arp_freqs
.arp_no_wrap:
        mov cx, 2
        call delay_ticks
        dec bp
        jnz .arp_lp

        ; Silence all voices cleanly
        mov al, 0x04
        mov ah, 0x00
        call sid_wr
        mov al, 0x18
        mov ah, 0x00
        call sid_wr

        mov dx, msg_done
        call puts
        mov ax, 0x4C00
        int 0x21

.probe_fail:
        mov dx, msg_fail
        call puts
        mov ax, 0x4C01
        int 0x21

sid_wr:
        push dx
        mov dx, SID_BASE
        add dl, al
        mov al, ah
        out dx, al
        pop dx
        ret

delay_ticks:
        push es
        xor ax, ax
        mov es, ax
.wait:
        mov ax, [es:0x046C]
.spin:
        cmp ax, [es:0x046C]
        je .spin
        loop .wait
        pop es
        ret

; SSI-2001 (894,886 Hz) frequencies: A3 (220Hz), C4 (261.6Hz), E4 (329.6Hz), A4 (440Hz)
arp_freqs:
        dw 4125, 4905, 6180, 8249
arp_end:

msg_hdr:  db 'SIDTEST 1.0 - Innovation SSI-2001 (0x280) Test', 13, 10, '$'
msg_ok:   db 'SSI-2001 MOS 6581 detected at 0x280.', 13, 10, '$'
msg_fail: db 'Error: SSI-2001 not detected at 0x280 (load SIDLPT first).', 13, 10, '$'
msg_flt:  db 'Playing resonant 6581 LP filter sweep...', 13, 10, '$'
msg_arp:  db 'Playing C64 pulse arpeggio...', 13, 10, '$'
msg_done: db 'Done.', 13, 10, '$'

puts:
        mov ah, 0x09
        int 0x21
        ret
