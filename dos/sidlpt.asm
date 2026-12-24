; SIDLPT.COM - Innovation SSI-2001 (MOS 6581 SID) DOS TSR for py32vox Mode 8
; Assemble: nasm -f bin -Wall -Wno-reloc-abs-word -Werror -o SIDLPT.COM sidlpt.asm
;
; Usage:
;   SIDLPT [LPT1|LPT2|LPT3] [280|2A0|2C0|2E0] [ENT]
;   SIDLPT STATUS
;   SIDLPT UNLOAD
;
; Requires 386+ CPU with EMM386 4.46+ or QEMM 7.03+.
; Traps base+0..base+31 (default 0x280..0x29F), forwards SID writes to py32vox
; Mode 8 over LPT, and emulates OSC3/ENV3 readback for SSI-2001 card detection.
; Optional ENT switch also traps port 0x200 (MicroProse The Entertainer ID 0xA5).

        bits 16
        cpu 386
        org 0x0100

        jmp main

; ============================================================================
; Resident data and handlers
; ============================================================================

amis_header:
        db 'PY32VOX '
        db 'SIDLPT  '
        db 0
        dw cfg_block

cfg_block:
cfg_lpt_idx:    db 0            ; 0=LPT1, 1=LPT2, 2=LPT3
cfg_emm_type:   db 0            ; 1=EMM386, 2=QEMM
cfg_base_port:  dw 0x0280       ; trapped SSI-2001 base port
cfg_lpt_port:   dw 0x0378       ; LPT data port (ctrl = +2)
cfg_emm_handle: dw 0            ; EMM386 virtualization handle
cfg_qpi_entry:  dd 0            ; QEMM QPI far entry point
cfg_ent_mode:   db 0            ; 1 = also trap 0x200 -> 0xA5 (The Entertainer)
cfg_ent_handle: dw 0            ; second EMM386 handle for 0x200 if ENT enabled

; Minimal SID shadow state for card detection (OSC3/ENV3 + bus hold)
sid_last_bus:   db 0
sid_v3_flo:     db 0
sid_v3_fhi:     db 0
sid_v3_ctrl:    db 0
sid_osc3:       db 0x37

amis_handler:
        jmp short amis_entry
amis_next:
        dd 0
        dw 0x424B
        db 0
        jmp short amis_retf
        times 7 db 0
amis_entry:
        db 0x80, 0xFC           ; cmp ah, imm8
amis_id:
        db 0xFF
        je amis_match
        jmp far [cs:amis_next]
amis_match:
        test al, al
        je amis_install_check
        cmp al, 4
        je amis_hook_table
        xor al, al
        iret
amis_install_check:
        mov al, 0xFF
        mov cx, 0x0100          ; version 1.0
        mov dx, cs
        mov di, amis_header
        iret
amis_hook_table:
        mov dx, cs
        mov bx, amis_hooks
        iret

amis_hooks:
        db 0x2D
        dw amis_handler

amis_retf:
        retf

; EMM386 dispatch table for 32 SSI-2001 ports (base+0 .. base+31)
        align 2
emm386_table:
%assign p 0
%rep 32
        dw 0x0280 + p, emm386_io_handler
%assign p p+1
%endrep

; Optional EMM386 table for MicroProse The Entertainer ID port 0x200
emm386_ent_table:
        dw 0x0200, emm386_ent_handler

emm386_ent_handler:
        test cl, 4
        jnz .done
        mov al, 0xA5
.done:
        clc
        retf

qemm_retf:
        retf

qemm_handler:
        jmp short qemm_entry
qemm_next:
        dd 0
        dw 0x424B
        db 0
        jmp short qemm_retf
        times 7 db 0
qemm_entry:
        cmp byte [cs:cfg_ent_mode], 0
        je .check_sid
        cmp dx, 0x0200
        jne .check_sid
        test cl, 4
        jnz .ent_ret
        mov al, 0xA5
.ent_ret:
        retf
.check_sid:
        cmp dx, [cs:cfg_base_port]
        jb qemm_chain
        push ax
        mov ax, [cs:cfg_base_port]
        add ax, 32
        cmp dx, ax
        pop ax
        jae qemm_chain
        push ds
        push cs
        pop ds
        call sid_dispatch
        pop ds
        retf
qemm_chain:
        jmp far [cs:qemm_next]

emm386_io_handler:
        push ds
        push cs
        pop ds
        push dx
        call sid_dispatch
        pop dx
        pop ds
        clc
        retf

; ----------------------------------------------------------------------------
; SSI-2001 I/O dispatcher (DS=CS, DX=port, CL bit 2: 1=OUT 0=IN, AL=data)
; ----------------------------------------------------------------------------
sid_dispatch:
        and dx, 0x001F
        test cl, 4
        jz sid_read

        ; ---- OUT write ----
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
        ; 1. Latch SID register address DL (BH=0x05 pre-assert PF0=0, BL=0x0D SELIN fall)
        push ax
        mov al, dl
        mov bx, 0x050D
        call lpt_write_pulse
        pop ax
        ; 2. Write SID register data AL (BL=0x0C PF0=1 + SELIN fall)
        mov bx, 0x000C
        call lpt_write_pulse

.wr_done:
        pop dx
        pop bx
        pop ax
        ret

; Write AL to LPT data, optional pre-ctrl BH (if nonzero), strobe BL, hold, idle 0x04
lpt_write_pulse:
        mov dx, [cfg_lpt_port]
        out dx, al
        add dx, 2
        test bh, bh
        jz .no_pre
        mov al, bh
        out dx, al
.no_pre:
        mov al, bl
        out dx, al
        in al, dx
        mov al, 0x04
        out dx, al
        ret

; ---- IN read (OSC3/ENV3 detection + paddles + 6581 bus hold) ----
sid_read:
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
        ; Return changing waveform byte while Voice 3 is active (passes game detection)
        mov al, [sid_v3_ctrl]
        test al, 0x08           ; Test bit holds oscillator at 0
        jnz .rd_zero
        test al, 0xF0           ; Any waveform enabled?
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

        align 16
resident_end:

; ============================================================================
; Transient setup, CLI parser, AMIS check, EMM386/QEMM install & unload
; ============================================================================

MODE_LOAD   equ 0
MODE_STATUS equ 1
MODE_UNLOAD equ 2
MODE_HELP   equ 3

req_mode:       db MODE_LOAD
found_free_id:  db 0
free_amis_id:   db 0
res_seg:        dw 0
res_cfg_off:    dw 0
qpi_buf:        dd 0
emm_ver_buf:    db 2, 0

main:
        mov dx, msg_banner
        call puts

        ; Check 386+ CPU
        pushf
        pop ax
        mov bx, ax
        or ax, 0x3000
        push ax
        popf
        pushf
        pop ax
        push bx
        popf
        test ax, 0x3000
        jnz .cpu_ok
        mov dx, msg_no386
        call puts
        mov ax, 0x4C01
        int 0x21
.cpu_ok:

        call parse_cmdline
        cmp byte [req_mode], MODE_HELP
        jne .scan_amis
        mov dx, msg_usage
        call puts
        mov ax, 0x4C00
        int 0x21

.scan_amis:
        xor cx, cx
.amis_loop:
        push cx
        mov ah, cl
        xor al, al
        int 0x2D
        pop cx
        cmp al, 0x00
        je .amis_free
        cmp al, 0xFF
        jne .amis_next
        push es
        push si
        push di
        push cx
        mov es, dx
        mov si, amis_header
        mov cx, 16
        repe cmpsb
        pop cx
        pop di
        pop si
        pop es
        jne .amis_next
        mov [res_seg], dx
        mov es, dx
        mov ax, [es:di + 17]
        mov [res_cfg_off], ax
        jmp .amis_done
.amis_free:
        cmp byte [found_free_id], 0
        jne .amis_next
        mov byte [found_free_id], 1
        mov [free_amis_id], cl
.amis_next:
        inc cl
        jnz .amis_loop
.amis_done:
        push ds
        pop es

        cmp byte [req_mode], MODE_STATUS
        je do_status
        cmp byte [req_mode], MODE_UNLOAD
        je do_unload
        jmp do_load

do_status:
        cmp word [res_seg], 0
        jne .loaded
        mov dx, msg_not_loaded
        call puts
        mov ax, 0x4C00
        int 0x21
.loaded:
        mov es, [res_seg]
        mov bx, [res_cfg_off]
        call print_cfg_status
        mov ax, 0x4C00
        int 0x21

do_unload:
        cmp word [res_seg], 0
        jne .have_res
        mov dx, msg_not_loaded
        call puts
        mov ax, 0x4C01
        int 0x21
.have_res:
        mov es, [res_seg]
        mov bx, [res_cfg_off]
        cmp byte [es:bx + 1], 1
        je .un_emm386
        cmp byte [es:bx + 1], 2
        je .un_qemm
        jmp .un_fail

.un_emm386:
        cmp byte [es:bx + 12], 0
        je .un_emm_main
        push bx
        mov si, [es:bx + 13]    ; optional ENT handle
        mov ax, 0x4A15
        mov bx, 1
        stc
        int 0x2F
        pop bx
.un_emm_main:
        mov si, [es:bx + 6]
        mov ax, 0x4A15
        mov bx, 1
        stc
        int 0x2F
        jc .un_fail
        jmp .un_unhook

.un_qemm:
        cmp byte [es:bx + 12], 0
        je .q_clr_sid
        mov dx, 0x0200
        mov ax, 0x1A0A
        call far [es:bx + 8]
.q_clr_sid:
        mov dx, [es:bx + 2]
        mov cx, 32
.q_clrlp:
        push cx
        mov ax, 0x1A0A
        call far [es:bx + 8]
        inc dx
        pop cx
        loop .q_clrlp
        mov ax, 0x1A06
        call far [es:bx + 8]
        mov ax, es
        cmp ax, [res_seg]
        jne .un_fail
        mov es, [res_seg]
        mov di, [es:qemm_next]
        mov ax, [es:qemm_next + 2]
        push es
        mov es, ax
        mov bx, [res_cfg_off]
        push ds
        mov ds, [res_seg]
        mov ax, 0x1A07
        call far [ds:bx + 8]
        pop ds
        pop es

.un_unhook:
        mov ax, 0x352D
        int 0x21
        mov ax, es
        cmp ax, [res_seg]
        jne .un_fail
        push ds
        mov ds, [res_seg]
        mov dx, [amis_next]
        mov ax, [amis_next + 2]
        mov ds, ax
        mov ax, 0x252D
        int 0x21
        pop ds
        mov es, [res_seg]
        mov ah, 0x49
        int 0x21
        mov dx, msg_unloaded
        call puts
        mov ax, 0x4C00
        int 0x21

.un_fail:
        mov dx, msg_unload_fail
        call puts
        mov ax, 0x4C01
        int 0x21

do_load:
        cmp word [res_seg], 0
        je .not_already
        mov dx, msg_already
        call puts
        mov ax, 0x4C01
        int 0x21
.not_already:
        cmp byte [found_free_id], 0
        jne .have_id
        mov dx, msg_no_amis
        call puts
        mov ax, 0x4C01
        int 0x21
.have_id:
        xor ax, ax
        mov es, ax
        mov bl, [cfg_lpt_idx]
        xor bh, bh
        shl bx, 1
        mov ax, [es:0x0408 + bx]
        push ds
        pop es
        test ax, ax
        jnz .lpt_ok
        mov dx, msg_no_lpt
        call puts
        mov ax, 0x4C01
        int 0x21
.lpt_ok:
        mov [cfg_lpt_port], ax

        ; Patch EMM386 table for cfg_base_port + 0..31
        mov ax, [cfg_base_port]
        mov di, emm386_table
        mov cx, 32
.patch_tbl:
        mov [di], ax
        add di, 4
        inc ax
        loop .patch_tbl

        ; Reset py32vox Mode 8 via LPT (0x00 -> 0x04 idle)
        mov dx, [cfg_lpt_port]
        add dx, 2
        mov al, 0x00
        out dx, al
        in al, dx
        in al, dx
        mov al, 0x04
        out dx, al

        call try_qemm
        jc .try_emm
        mov byte [cfg_emm_type], 2
        jmp .hook_amis
.try_emm:
        call try_emm386
        jc .no_emm
        mov byte [cfg_emm_type], 1
        jmp .hook_amis
.no_emm:
        mov dx, msg_no_emm
        call puts
        mov ax, 0x4C01
        int 0x21

.hook_amis:
        mov al, [free_amis_id]
        mov [amis_id], al
        mov ax, 0x352D
        int 0x21
        mov [amis_next], bx
        mov [amis_next + 2], es
        mov dx, amis_handler
        mov ax, 0x252D
        int 0x21

        push ds
        pop es
        mov bx, cfg_block
        call print_cfg_status

        mov ax, [0x002C]
        test ax, ax
        jz .stay
        mov es, ax
        mov ah, 0x49
        int 0x21
        mov word [0x002C], 0
.stay:
        mov dx, resident_end + 15
        shr dx, 4
        mov ax, 0x3100
        int 0x21

try_emm386:
        mov ax, 0x3D00
        mov dx, dev_emm386
        int 0x21
        jc .fail
        mov bx, ax
        mov ax, 0x4402
        mov cx, 2
        mov dx, emm_ver_buf
        mov byte [emm_ver_buf], 2
        int 0x21
        pushf
        mov ah, 0x3E
        int 0x21
        popf
        jc .fail
        cmp byte [emm_ver_buf], 4
        jb .fail
        ja .ver_ok
        cmp byte [emm_ver_buf + 1], 46
        jb .fail
.ver_ok:
        xor edx, edx
        mov dx, [cfg_base_port]
        add dx, 31
        shl edx, 16
        mov dx, [cfg_base_port]
        mov cx, 32
        push cs
        pop es
        mov si, emm386_table
        mov di, resident_end
        mov ax, 0x4A15
        xor bx, bx
        stc
        int 0x2F
        jc .fail
        mov [cfg_emm_handle], ax

        cmp byte [cfg_ent_mode], 0
        je .ok
        mov edx, 0x02000200
        mov cx, 1
        push cs
        pop es
        mov si, emm386_ent_table
        mov di, resident_end
        mov ax, 0x4A15
        xor bx, bx
        stc
        int 0x2F
        jc .ok
        mov [cfg_ent_handle], ax
.ok:
        clc
        ret
.fail:
        stc
        ret

try_qemm:
        mov ax, 0x3D00
        mov dx, dev_qemm
        int 0x21
        jc .fail
        mov bx, ax
        mov ax, 0x4402
        mov cx, 4
        mov dx, qpi_buf
        int 0x21
        pushf
        mov ah, 0x3E
        int 0x21
        popf
        jc .fail
        mov eax, [qpi_buf]
        mov [cfg_qpi_entry], eax
        mov ah, 3
        call far [cfg_qpi_entry]
        cmp bx, 0x0703
        jb .fail
        mov ax, 0x1A06
        call far [cfg_qpi_entry]
        mov [qemm_next], di
        mov [qemm_next + 2], es
        push cs
        pop es
        mov di, qemm_handler
        mov ax, 0x1A07
        call far [cfg_qpi_entry]
        mov dx, [cfg_base_port]
        mov cx, 32
.trap_lp:
        push cx
        mov ax, 0x1A09
        call far [cfg_qpi_entry]
        inc dx
        pop cx
        loop .trap_lp
        cmp byte [cfg_ent_mode], 0
        je .q_ok
        mov dx, 0x0200
        mov ax, 0x1A09
        call far [cfg_qpi_entry]
.q_ok:
        clc
        ret
.fail:
        stc
        ret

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
.copy_tok:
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
        jae .skip_char
        mov [di + bx], al
        inc bx
.skip_char:
        inc si
        dec cx
        jmp .copy_tok
.tok_end:
        mov byte [di + bx], 0

        mov dx, tok_lpt1
        call streq
        je .set_lpt1
        mov dx, tok_lpt2
        call streq
        je .set_lpt2
        mov dx, tok_lpt3
        call streq
        je .set_lpt3
        mov dx, tok_280
        call streq
        je .set_280
        mov dx, tok_2a0
        call streq
        je .set_2a0
        mov dx, tok_2c0
        call streq
        je .set_2c0
        mov dx, tok_2e0
        call streq
        je .set_2e0
        mov dx, tok_ent
        call streq
        je .set_ent
        mov dx, tok_status
        call streq
        je .set_status
        mov dx, tok_unload
        call streq
        je .set_unload
        mov byte [req_mode], MODE_HELP
        ret

.set_lpt1:   mov byte [cfg_lpt_idx], 0
             jmp .skip_ws
.set_lpt2:   mov byte [cfg_lpt_idx], 1
             jmp .skip_ws
.set_lpt3:   mov byte [cfg_lpt_idx], 2
             jmp .skip_ws
.set_280:    mov word [cfg_base_port], 0x0280
             jmp .skip_ws
.set_2a0:    mov word [cfg_base_port], 0x02A0
             jmp .skip_ws
.set_2c0:    mov word [cfg_base_port], 0x02C0
             jmp .skip_ws
.set_2e0:    mov word [cfg_base_port], 0x02E0
             jmp .skip_ws
.set_ent:    mov byte [cfg_ent_mode], 1
             jmp .skip_ws
.set_status: mov byte [req_mode], MODE_STATUS
             jmp .skip_ws
.set_unload: mov byte [req_mode], MODE_UNLOAD
             jmp .skip_ws
.done:
        ret

streq:
        push si
        push di
        mov si, tok_buf
        mov di, dx
.lp:
        mov al, [si]
        cmp al, [di]
        jne .neq
        test al, al
        jz .eq
        inc si
        inc di
        jmp .lp
.eq:
        xor ax, ax
.neq:
        pop di
        pop si
        ret

print_cfg_status:
        mov dx, msg_active_1
        call puts
        mov ax, [es:bx + 2]
        call put_hex16
        mov dx, msg_active_2
        call puts
        mov dl, [es:bx]
        add dl, '1'
        mov ah, 0x02
        int 0x21
        mov dx, msg_active_3
        call puts
        mov ax, [es:bx + 4]
        call put_hex16
        mov dx, msg_crlf
        call puts
        ret

put_hex16:
        push cx
        mov cx, 4
.hlp:
        rol ax, 4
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

dev_emm386:     db 'EMMXXXX0', 0
dev_qemm:       db 'EMMQXXX0', 0

tok_lpt1:       db 'LPT1', 0
tok_lpt2:       db 'LPT2', 0
tok_lpt3:       db 'LPT3', 0
tok_280:        db '280', 0
tok_2a0:        db '2A0', 0
tok_2c0:        db '2C0', 0
tok_2e0:        db '2E0', 0
tok_ent:        db 'ENT', 0
tok_status:     db 'STATUS', 0
tok_unload:     db 'UNLOAD', 0
tok_buf:        times 16 db 0

msg_banner:     db 'SIDLPT 1.0 - Innovation SSI-2001 (MOS 6581) TSR for py32vox (Mode 8)', 13, 10, '$'
msg_usage:      db 'Usage: SIDLPT [LPT1|LPT2|LPT3] [280|2A0|2C0|2E0] [ENT]', 13, 10
                db '       SIDLPT STATUS', 13, 10
                db '       SIDLPT UNLOAD', 13, 10, '$'
msg_no386:      db 'Error: 386 or later CPU required.', 13, 10, '$'
msg_no_emm:     db 'Error: Requires EMM386 4.46+ or QEMM 7.03+.', 13, 10, '$'
msg_no_lpt:     db 'Error: Selected LPT port not present.', 13, 10, '$'
msg_no_amis:    db 'Error: No free AMIS multiplex ID.', 13, 10, '$'
msg_already:    db 'SIDLPT is already loaded.', 13, 10, '$'
msg_not_loaded: db 'SIDLPT is not loaded.', 13, 10, '$'
msg_unloaded:   db 'SIDLPT unloaded.', 13, 10, '$'
msg_unload_fail:db 'Error: Could not unload SIDLPT.', 13, 10, '$'
msg_active_1:   db 'Active: SSI-2001 SID at 0x$'
msg_active_2:   db ' -> LPT$'
msg_active_3:   db ' (0x$'
msg_crlf:       db ')', 13, 10, '$'
