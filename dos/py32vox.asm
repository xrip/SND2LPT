; PY32VOX.COM - DOS mode-switching utility for py32vox (8086+ compatible)
; Assemble: nasm -f bin -Wall -Wno-reloc-abs-word -Werror -o PY32VOX.COM py32vox.asm
;
; Usage:
;   PY32VOX [LPT1|LPT2|LPT3|ADDRxxx] [SET] <DEVICE>
;   PY32VOX LIST
;   PY32VOX HELP
;
; Devices (modes 0..9):
;   COVOX  STEREO  FTL  DSS  OPL2  TND (TANDY)  CMS  MIDI (S2P)  SID (SSI)  AY (CSM, SM)
;
; Uses the picovox write-only LPT control sequence (CONTROL_SEND=0x0E,
; CONTROL_CLEAR=0x0B, even-parity byte 0xC0 | ((code & 31) << 1) | parity)
; without failing on unwired SLCT/ERR pins.

        bits 16
        cpu 8086
        org 0x0100

CONTROL_SEND    equ 0x0E
CONTROL_CLEAR   equ 0x0B

main:
        call parse_cmdline

        cmp byte [mode], MODE_HELP
        je do_help
        cmp byte [mode], MODE_LIST
        je do_list
        cmp byte [dev_found], 0
        je do_help

        ; Resolve LPT base address unless ADDRxxx was given
        cmp word [lpt_port], 0
        jne .port_ready
        xor ax, ax
        mov es, ax
        mov bl, [lpt_idx]
        xor bh, bh
        shl bx, 1
        mov ax, [es:0x0408 + bx]
        push ds
        pop es
        test ax, ax
        jnz .port_ok
        mov dx, msg_no_lpt
        call puts
        mov ax, 0x4C01
        int 0x21
.port_ok:
        mov [lpt_port], ax

.port_ready:
        ; Build picovox byte: 0xC0 | ((dev_code & 0x1F) << 1) | even_parity
        mov al, [dev_code]
        and al, 0x1F
        shl al, 1
        or al, 0xC0
        ; Set bit 0 so total count of 1 bits in AL is even (x86 PF=1 means even parity)
        test al, al
        jpe .parity_ok
        or al, 0x01
.parity_ok:
        ; Send CONTROL_SEND (0x0E) with data byte, hold ~55 ms (1-2 BIOS ticks) so
        ; py32vox finishes its 50 us debounce even under heavy synth load
        mov dx, [lpt_port]
        out dx, al
        add dx, 2
        mov al, CONTROL_SEND
        out dx, al
        call delay_2ticks

        ; Clear sequence (STROBE=0 rearms py32vox for the next command)
        mov dx, [lpt_port]
        xor al, al
        out dx, al
        add dx, 2
        mov al, CONTROL_CLEAR
        out dx, al
        call delay_2ticks

        ; Print confirmation
        mov dx, msg_ok_1
        call puts
        mov dx, [dev_label]
        call puts
        mov dx, msg_ok_2
        call puts
        mov ax, [lpt_port]
        call put_hex16
        mov dx, msg_ok_3
        call puts
        mov ax, 0x4C00
        int 0x21

do_list:
        mov dx, msg_list
        call puts
        mov ax, 0x4C00
        int 0x21

do_help:
        mov dx, msg_usage
        call puts
        mov ax, 0x4C00
        int 0x21

; ----------------------------------------------------------------------------
; Wait 2 BIOS timer ticks (~55..110 ms)
; ----------------------------------------------------------------------------
delay_2ticks:
        push es
        xor ax, ax
        mov es, ax
        mov cx, 2
.d_lp:
        mov ax, [es:0x046C]
.d_spin:
        cmp ax, [es:0x046C]
        je .d_spin
        loop .d_lp
        pop es
        ret

; ----------------------------------------------------------------------------
; Command-line parser
; ----------------------------------------------------------------------------
MODE_SET  equ 0
MODE_LIST equ 1
MODE_HELP equ 2

parse_cmdline:
        mov si, 0x0081
        mov cl, [0x0080]
        xor ch, ch
.skip_ws:
        test cx, cx
        jz .done
        mov al, [si]
        cmp al, ' '
        je .next_ws
        cmp al, 9
        je .next_ws
        cmp al, 13
        je .done
        jmp .tok
.next_ws:
        inc si
        dec cx
        jmp .skip_ws
.tok:
        mov di, tok_buf
        xor bx, bx
.copy:
        test cx, cx
        jz .tok_end
        mov al, [si]
        cmp al, ' '
        je .tok_end
        cmp al, 9
        je .tok_end
        cmp al, 13
        je .tok_end
        cmp al, 'a'
        jb .no_up
        cmp al, 'z'
        ja .no_up
        sub al, 32
.no_up:
        cmp bx, 15
        jae .skip_ch
        mov [di + bx], al
        inc bx
.skip_ch:
        inc si
        dec cx
        jmp .copy
.tok_end:
        mov byte [di + bx], 0

        ; Optional keywords: SET, LIST, HELP, LPT1..3, ADDRxxx
        mov dx, tok_set
        call streq
        je .skip_ws
        mov dx, tok_list
        call streq
        je .set_list
        mov dx, tok_help
        call streq
        je .set_help
        mov dx, tok_lpt1
        call streq
        je .set_lpt1
        mov dx, tok_lpt2
        call streq
        je .set_lpt2
        mov dx, tok_lpt3
        call streq
        je .set_lpt3

        ; Check ADDRxxxx / ADDR0xXXXX prefix
        cmp byte [tok_buf], 'A'
        jne .match_dev
        cmp byte [tok_buf + 1], 'D'
        jne .match_dev
        cmp byte [tok_buf + 2], 'D'
        jne .match_dev
        cmp byte [tok_buf + 3], 'R'
        jne .match_dev
        call parse_addr
        jc .set_help
        jmp .skip_ws

.match_dev:
        push si
        push cx
        mov si, dev_table
.dev_lp:
        mov dx, [si]
        test dx, dx
        jz .dev_miss
        call streq
        je .dev_hit
        add si, 6
        jmp .dev_lp
.dev_hit:
        mov al, [si + 2]
        mov [dev_code], al
        mov ax, [si + 4]
        mov [dev_label], ax
        mov byte [dev_found], 1
        pop cx
        pop si
        jmp .skip_ws
.dev_miss:
        pop cx
        pop si
        jmp .set_help

.set_lpt1: mov byte [lpt_idx], 0
           mov word [lpt_port], 0
           jmp .skip_ws
.set_lpt2: mov byte [lpt_idx], 1
           mov word [lpt_port], 0
           jmp .skip_ws
.set_lpt3: mov byte [lpt_idx], 2
           mov word [lpt_port], 0
           jmp .skip_ws
.set_list: mov byte [mode], MODE_LIST
           ret
.set_help: mov byte [mode], MODE_HELP
           ret
.done:
        ret

; Parse hex address starting at tok_buf+4 (skips optional "0X") -> lpt_port
parse_addr:
        push si
        mov si, tok_buf + 4
        cmp byte [si], '0'
        jne .hex_go
        cmp byte [si + 1], 'X'
        jne .hex_go
        add si, 2
.hex_go:
        xor ax, ax
        xor bx, bx              ; digit count
.hex_lp:
        mov dl, [si]
        test dl, dl
        jz .hex_done
        cmp dl, '0'
        jb .hex_err
        cmp dl, '9'
        jbe .hex_num
        cmp dl, 'A'
        jb .hex_err
        cmp dl, 'F'
        ja .hex_err
        sub dl, 'A' - 10
        jmp .hex_acc
.hex_num:
        sub dl, '0'
.hex_acc:
        shl ax, 1
        shl ax, 1
        shl ax, 1
        shl ax, 1
        or al, dl
        inc bx
        inc si
        jmp .hex_lp
.hex_done:
        test bx, bx
        jz .hex_err
        cmp bx, 4
        ja .hex_err
        test ax, ax
        jz .hex_err
        mov [lpt_port], ax
        pop si
        clc
        ret
.hex_err:
        pop si
        stc
        ret

; Compare zero-terminated tok_buf with string at DS:DX (ZF=1 if equal)
streq:
        push si
        push di
        mov si, tok_buf
        mov di, dx
.lp:
        mov al, [si]
        cmp al, [di]
        jne .done
        test al, al
        jz .done
        inc si
        inc di
        jmp .lp
.done:
        pop di
        pop si
        ret

put_hex16:
        push cx
        mov cx, 4
.hlp:
        push cx
        mov cl, 4
        rol ax, cl
        pop cx
        push ax
        and al, 0x0F
        add al, '0'
        cmp al, '9'
        jbe .hd
        add al, 7
.hd:
        mov dl, al
        mov ah, 0x02
        int 0x21
        pop ax
        loop .hlp
        pop cx
        ret

puts:
        mov ah, 0x09
        int 0x21
        ret

; ============================================================================
; Data tables and messages
; ============================================================================

mode:           db MODE_SET
lpt_idx:        db 0
lpt_port:       dw 0
dev_found:      db 0
dev_code:       db 0
dev_label:      dw 0
tok_buf:        times 16 db 0

tok_set:        db 'SET', 0
tok_list:       db 'LIST', 0
tok_help:       db 'HELP', 0
tok_lpt1:       db 'LPT1', 0
tok_lpt2:       db 'LPT2', 0
tok_lpt3:       db 'LPT3', 0

; Device lookup table: dw name_ptr, dw pcvx_code, dw display_label_ptr
dev_table:
        dw dn_covox,  0x02, lbl_covox
        dw dn_stereo, 0x03, lbl_stereo
        dw dn_ftl,    0x04, lbl_ftl
        dw dn_dss,    0x05, lbl_dss
        dw dn_opl2,   0x06, lbl_opl2
        dw dn_tnd,    0x07, lbl_tnd
        dw dn_tandy,  0x07, lbl_tnd
        dw dn_cms,    0x08, lbl_cms
        dw dn_midi,   0x09, lbl_midi
        dw dn_s2p,    0x09, lbl_midi
        dw dn_sid,    0x0A, lbl_sid
        dw dn_ssi,    0x0A, lbl_sid
        dw dn_ay,     0x0B, lbl_ay
        dw dn_csm,    0x0B, lbl_ay
        dw dn_sm,     0x0B, lbl_ay
        dw 0

dn_covox:       db 'COVOX', 0
dn_stereo:      db 'STEREO', 0
dn_ftl:         db 'FTL', 0
dn_dss:         db 'DSS', 0
dn_opl2:        db 'OPL2', 0
dn_tnd:         db 'TND', 0
dn_tandy:       db 'TANDY', 0
dn_cms:         db 'CMS', 0
dn_midi:        db 'MIDI', 0
dn_s2p:         db 'S2P', 0
dn_sid:         db 'SID', 0
dn_ssi:         db 'SSI', 0
dn_ay:          db 'AY', 0
dn_csm:         db 'CSM', 0
dn_sm:          db 'SM', 0

lbl_covox:      db '0: Covox Speech Thing$'
lbl_stereo:     db '1: Stereo-On-1$'
lbl_ftl:        db '2: FTL Sound Adapter$'
lbl_dss:        db '3: Disney Sound Source$'
lbl_opl2:       db '4: OPL2LPT (YM3812)$'
lbl_tnd:        db '5: TNDLPT (NCR 8496)$'
lbl_cms:        db '6: CMSLPT (2x SAA1099)$'
lbl_midi:       db '7: DreamBlaster S2P (GM MIDI)$'
lbl_sid:        db '8: Innovation SSI-2001 (MOS 6581 SID)$'
lbl_ay:         db '9: Covox Sound Master / Dual AY8930$'

msg_ok_1:       db 'py32vox switched to mode $'
msg_ok_2:       db ' on LPT 0x$'
msg_ok_3:       db '.', 13, 10, '$'
msg_no_lpt:     db 'Error: Selected LPT port not present.', 13, 10, '$'

msg_usage:      db 'PY32VOX 1.0 - Mode switcher for py32vox (modes 0..9)', 13, 10
                db 'Usage: PY32VOX [LPT1|LPT2|LPT3|ADDRxxx] [SET] <DEVICE>', 13, 10
                db '       PY32VOX LIST', 13, 10
                db 'Example: PY32VOX MIDI   or   PY32VOX LPT1 SET SID', 13, 10, '$'

msg_list:       db 'Supported py32vox devices:', 13, 10
                db '  COVOX       - Mode 0: Covox Speech Thing (96 kHz)', 13, 10
                db '  STEREO      - Mode 1: Stereo-On-1 (96 kHz)', 13, 10
                db '  FTL         - Mode 2: FTL Sound Adapter (96 kHz)', 13, 10
                db '  DSS         - Mode 3: Disney Sound Source (7 kHz)', 13, 10
                db '  OPL2        - Mode 4: OPL2LPT / AdLib (32 kHz)', 13, 10
                db '  TND (TANDY) - Mode 5: TNDLPT / Tandy 3-Voice (48 kHz)', 13, 10
                db '  CMS         - Mode 6: CMSLPT / Game Blaster (48 kHz)', 13, 10
                db '  MIDI (S2P)  - Mode 7: DreamBlaster S2P General MIDI (24 kHz)', 13, 10
                db '  SID (SSI)   - Mode 8: Innovation SSI-2001 MOS 6581 (32 kHz)', 13, 10
                db '  AY (CSM/SM) - Mode 9: Covox Sound Master / Dual AY8930 (32 kHz)', 13, 10, '$'
