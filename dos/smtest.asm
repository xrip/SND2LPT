; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; SMTEST.COM - Covox Sound Master (AY8930 + DAC) test utility for DOS
; Assemble: nasm -f bin -o SMTEST.COM smtest.asm
;
; Probes Sound Master register readback at 0x220/0x221, plays a 3-voice
; compatible chord, a stereo pan sweep (R14/R15), an AY8930 expanded-mode
; duty-cycle sweep, and a short 8-bit direct DAC beep on 0x222.

        bits 16
        org 0x0100

CSM_BASE equ 0x0220

main:
        mov dx, msg_hdr
        call puts

        ; 1. Probe register readback on 0x220/0x221 (matches real game detection)
        mov al, 0
        mov ah, 0x5A
        call ay_wr
        mov al, 0
        call ay_rd
        cmp al, 0x5A
        jne .probe_fail

        ; Verify R15 pull-up readback (0xF0 when Port B is input)
        mov al, 7
        mov ah, 0x3F
        call ay_wr
        mov al, 15
        call ay_rd
        cmp al, 0xF0
        jne .probe_fail

        mov dx, msg_ok
        call puts

        ; 2. Compatible mode C4-E4-G4 chord (1,789,773 Hz / (16 * period))
        ;    C4=261.6Hz -> 428 (0x01AC), E4=329.6Hz -> 339 (0x0153), G4=392Hz -> 285 (0x011D)
        mov dx, msg_chord
        call puts
        mov al, 0
        mov ah, 0xAC
        call ay_wr
        mov al, 1
        mov ah, 0x01
        call ay_wr
        mov al, 2
        mov ah, 0x53
        call ay_wr
        mov al, 3
        mov ah, 0x01
        call ay_wr
        mov al, 4
        mov ah, 0x1D
        call ay_wr
        mov al, 5
        mov ah, 0x01
        call ay_wr
        ; Enable Port A/B output + tones A,B,C; full stereo volume
        mov al, 7
        mov ah, 0xC0 | 0x38
        call ay_wr
        mov al, 14
        mov ah, 0xFF
        call ay_wr
        mov al, 15
        mov ah, 0x90            ; mono + Ch C enabled
        call ay_wr
        mov al, 8
        mov ah, 0x0E
        call ay_wr
        mov al, 9
        mov ah, 0x0E
        call ay_wr
        mov al, 10
        mov ah, 0x0E
        call ay_wr
        mov cx, 14              ; ~0.75 s
        call delay_ticks

        ; 3. Stereo separation (IOB4=0 -> Ch A Right, Ch B Left)
        mov al, 15
        mov ah, 0x80
        call ay_wr
        mov cx, 14
        call delay_ticks

        ; 4. AY8930 Expanded Mode: narrow pulse (duty 0) -> square (duty 4) on A4 (254)
        mov dx, msg_exp
        call puts
        mov al, 13
        mov ah, 0xA0            ; Expanded Mode Bank A
        call ay_wr
        mov al, 0
        mov ah, 0xFE
        call ay_wr
        mov al, 1
        mov ah, 0x00
        call ay_wr
        mov al, 7
        mov ah, 0x3E            ; tone A only
        call ay_wr
        mov al, 8
        mov ah, 0x1C            ; 5-bit volume 28
        call ay_wr
        mov al, 13
        mov ah, 0xB0            ; Bank B
        call ay_wr
        xor bl, bl
.duty_lp:
        mov al, 6               ; Bank B R6 = Ch A duty (0..8)
        mov ah, bl
        call ay_wr
        mov cx, 3
        call delay_ticks
        inc bl
        cmp bl, 9
        jb .duty_lp

        ; Return to Compatible Mode and silence PSG
        mov al, 13
        mov ah, 0x00
        call ay_wr
        mov al, 7
        mov ah, 0x3F
        call ay_wr

        ; 5. Sound Master 8-bit direct DAC tone on 0x222
        mov dx, msg_dac
        call puts
        mov cx, 400
.dac_lp:
        mov dx, CSM_BASE + 2
        mov al, 0xC0
        out dx, al
        call short_wait
        mov al, 0x40
        out dx, al
        call short_wait
        loop .dac_lp
        mov dx, CSM_BASE + 2
        mov al, 0x80            ; center silence
        out dx, al

        mov dx, msg_done
        call puts
        mov ax, 0x4C00
        int 0x21

.probe_fail:
        mov dx, msg_fail
        call puts
        mov ax, 0x4C01
        int 0x21

; Write AY register AL = value AH
ay_wr:
        mov dx, CSM_BASE
        out dx, al
        inc dx
        mov al, ah
        out dx, al
        ret

; Read AY register AL -> AL
ay_rd:
        mov dx, CSM_BASE
        out dx, al
        inc dx
        in al, dx
        ret

; Delay CX BIOS timer ticks (~55 ms each)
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

short_wait:
        push cx
        mov cx, 300
.sw:
        in al, 0x61
        loop .sw
        pop cx
        ret

puts:
        mov ah, 0x09
        int 0x21
        ret

msg_hdr:   db 'SMTEST 1.0 - Covox Sound Master (0x220) Test', 13, 10, '$'
msg_ok:    db 'Sound Master AY8930 detected at 0x220.', 13, 10, '$'
msg_fail:  db 'Error: Sound Master not detected at 0x220 (load SMLPT first).', 13, 10, '$'
msg_chord: db 'Playing compatible chord + stereo pan...', 13, 10, '$'
msg_exp:   db 'Playing AY8930 expanded-mode duty sweep...', 13, 10, '$'
msg_dac:   db 'Playing 8-bit direct DAC beep...', 13, 10, '$'
msg_done:  db 'Done.', 13, 10, '$'
