; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Command-line parser, hex parser, and console output helpers (8086-safe)

parse_cmdline:
        mov si, 0x0081
        mov cl, [0x0080]
        xor ch, ch
.skip_ws:
        mov di, tok_buf
        mov dx, 15
        call scan_token
        jnc .tok_end
        ret
.tok_end:

        mov dx, tok_set
        call streq
        je .skip_ws
        mov dx, tok_diag
        call streq
        je .set_diag
        mov dx, tok_pins
        call streq
        je .set_pins
        mov dx, tok_flash
        call streq
        je .set_flash
        mov dx, tok_list
        call streq
        je .set_list
        mov dx, tok_help
        call streq
        je .set_help
        mov dx, tok_status
        call streq
        je .set_status
        mov dx, tok_unload
        call streq
        je .set_unload
        mov dx, tok_notsr
        call streq
        je .set_notsr
        mov dx, tok_ent
        call streq
        je .set_ent
        mov dx, tok_lpt1
        call streq
        je .set_lpt1
        mov dx, tok_lpt2
        call streq
        je .set_lpt2
        mov dx, tok_lpt3
        call streq
        je .set_lpt3
        jmp .chk_addr

.set_diag:   mov byte [req_mode], REQ_DIAG
             jmp .skip_ws
.set_pins:   mov byte [req_mode], REQ_PINS
             jmp .skip_ws
.set_flash:  mov byte [req_mode], REQ_FLASH
             mov di, flash_path
             mov dx, 63
             call scan_token
             jmp .skip_ws
.set_lpt1:   mov byte [cfg_lpt_idx], 0
             jmp .skip_ws
.set_lpt2:   mov byte [cfg_lpt_idx], 1
             jmp .skip_ws
.set_lpt3:   mov byte [cfg_lpt_idx], 2
             jmp .skip_ws
.set_notsr:  mov byte [opt_notsr], 1
             jmp .skip_ws
.set_ent:    mov byte [cfg_ent_mode], 1
             jmp .skip_ws
.set_status: mov byte [req_mode], REQ_STATUS
             ret
.set_unload: mov byte [req_mode], REQ_UNLOAD
             ret
.set_list:   mov byte [req_mode], REQ_LIST
             ret
.set_help:   mov byte [req_mode], REQ_HELP
             ret

.chk_addr:
        ; Check ADDRxxxx (LPT base override)
        cmp word [tok_buf], 'AD'
        jne .chk_port_pfx
        cmp word [tok_buf + 2], 'DR'
        jne .chk_port_pfx
        push si
        mov si, tok_buf + 4
        call parse_hex16
        pop si
        jc .set_help
        mov [cfg_lpt_port], ax
        mov byte [cfg_lpt_idx], 0xFF
        jmp .skip_ws

.chk_port_pfx:
        ; Check PORTxxxx (emulated sound-card base override)
        cmp word [tok_buf], 'PO'
        jne .match_dev
        cmp word [tok_buf + 2], 'RT'
        jne .match_dev
        push si
        mov si, tok_buf + 4
        call parse_hex16
        pop si
        jc .set_help
        mov [user_base_port], ax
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
        add si, DEV_STRIDE
        jmp .dev_lp
.dev_hit:
        mov [dev_entry], si
        pop cx
        pop si
        jmp .skip_ws
.dev_miss:
        pop cx
        pop si
        ; Accept bare hex port number (e.g. 220, 280, 330, 388, C0)
        push si
        mov si, tok_buf
        call parse_hex16
        pop si
        jc .set_help
        mov [user_base_port], ax
        jmp .skip_ws

; Scan next whitespace-delimited uppercase token from DS:SI (CX left) into DS:DI (max DX chars).
; Returns CF=0 if token found, CF=1 if end of line reached.
scan_token:
.ws:
        test cx, cx
        jz .eof
        mov al, [si]
        cmp al, ' '
        je .nws
        cmp al, 9
        je .nws
        cmp al, 13
        je .eof
        xor bx, bx
.cp:
        test cx, cx
        jz .end
        mov al, [si]
        cmp al, ' '
        je .end
        cmp al, 9
        je .end
        cmp al, 13
        je .end
        cmp al, 'a'
        jb .no_up
        cmp al, 'z'
        ja .no_up
        sub al, 32
.no_up:
        cmp bx, dx
        jae .sk
        mov [di + bx], al
        inc bx
.sk:
        inc si
        dec cx
        jmp .cp
.nws:
        inc si
        dec cx
        jmp .ws
.end:
        mov byte [di + bx], 0
        clc
        ret
.eof:
        stc
        ret

; Parse 1..4 hex digits at DS:SI (skips optional "0X") -> AX, CF=0 ok / CF=1 err
parse_hex16:
        cmp byte [si], '0'
        jne .go
        cmp byte [si + 1], 'X'
        jne .go
        add si, 2
.go:
        xor ax, ax
        xor bx, bx
.lp:
        mov dl, [si]
        test dl, dl
        jz .end
        cmp dl, '0'
        jb .err
        cmp dl, '9'
        jbe .num
        cmp dl, 'A'
        jb .err
        cmp dl, 'F'
        ja .err
        sub dl, 'A' - 10
        jmp .acc
.num:
        sub dl, '0'
.acc:
        shl ax, 1
        shl ax, 1
        shl ax, 1
        shl ax, 1
        or al, dl
        inc bx
        inc si
        jmp .lp
.end:
        test bx, bx
        jz .err
        cmp bx, 4
        ja .err
        test ax, ax
        jz .err
        clc
        ret
.err:
        stc
        ret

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

; Print active TSR status from resident config block ES:BX
print_cfg_status:
        mov dx, msg_tsr_1
        call puts
        mov al, [es:bx + CFG_DEV_ID]
        call print_device
        mov dx, msg_tsr_2
        call puts
        mov ax, [es:bx + CFG_BASE_PORT]
        call put_hex16
        mov cl, [es:bx + CFG_PORT_CNT]
        cmp cl, 1
        jbe .no_range
        mov dl, '-'
        mov ah, 0x02
        int 0x21
        mov ax, [es:bx + CFG_BASE_PORT]
        xor ch, ch
        dec cx
        add ax, cx
        call put_hex16
.no_range:
        cmp byte [es:bx + CFG_ENT_MODE], 0
        je .no_ent
        mov dx, msg_tsr_ent
        call puts
.no_ent:
        mov dx, msg_tsr_3
        call puts
        mov ax, [es:bx + CFG_LPT_PORT]
        call put_hex16
        mov dx, msg_tsr_emm
        cmp byte [es:bx + CFG_EMM_TYPE], 1
        je .p_mgr
        mov dx, msg_tsr_qemm
.p_mgr:
        call puts
        ret

print_device:
        mov si, dev_table
.find_lbl:
        mov dx, [si]
        test dx, dx
        jz .lbl_done
        cmp [si + DEV_ID], al
        je .lbl_hit
        add si, DEV_STRIDE
        jmp .find_lbl
.lbl_hit:
        mov dx, [si + DEV_LABEL]
        call puts
.lbl_done:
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
