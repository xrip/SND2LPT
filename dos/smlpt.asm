; SMLPT.COM - Covox Sound Master (AY8930 + DAC) DOS TSR for py32vox Mode 8
; Assemble: nasm -f bin -o SMLPT.COM smlpt.asm
;
; Usage:
;   SMLPT [LPT1|LPT2|LPT3] [220|240|280|2C0]
;   SMLPT STATUS
;   SMLPT UNLOAD
;
; Requires 386+ CPU with EMM386 4.46+ or QEMM 7.03+.
; Traps base+0..base+15 (default 0x220..0x22F) and forwards AY8930 + DAC writes
; to py32vox Mode 8 over LPT while shadowing AY8930 registers for card detection.

        bits 16
        cpu 386
        org 0x0100

        jmp main

; ============================================================================
; Resident data and handlers (kept at top of COM image for tiny TSR footprint)
; ============================================================================

amis_header:
        db 'PY32VOX '           ; 8-byte vendor
        db 'SMLPT   '           ; 8-byte product
        db 0                    ; no description
        dw cfg_block            ; config pointer right after AMIS header

cfg_block:
cfg_lpt_idx:    db 0            ; 0=LPT1, 1=LPT2, 2=LPT3
cfg_emm_type:   db 0            ; 1=EMM386, 2=QEMM
cfg_base_port:  dw 0x0220       ; trapped Sound Master base port
cfg_lpt_port:   dw 0x0378       ; LPT data port (ctrl = +2)
cfg_emm_handle: dw 0            ; EMM386 virtualization handle
cfg_qpi_entry:  dd 0            ; QEMM QPI far entry point

; AY8930 shadow register file (matches 86Box snd_csm.c readback behavior)
ay_index:       db 0
ay_mode:        db 0            ; R13[7:4] (expanded when (mode & 0x0E) == 0x0A)
ay_regs:        times 32 db 0   ; Bank A [0..15], Bank B [16..31]

; IBM Interrupt Sharing Protocol (IISP) header for AMIS INT 2Dh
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

; EMM386 I/O dispatch table (16 ports: base+0 .. base+15)
        align 2
emm386_table:
%assign p 0
%rep 16
        dw 0x0220 + p, emm386_io_handler
%assign p p+1
%endrep

; QEMM QPI I/O callback with IISP chain header
qemm_handler:
        jmp short qemm_entry
qemm_next:
        dd 0
        dw 0x424B
        db 0
        jmp short amis_retf
        times 7 db 0
qemm_entry:
        cmp dx, [cs:cfg_base_port]
        jb qemm_chain
        push ax
        mov ax, [cs:cfg_base_port]
        add ax, 16
        cmp dx, ax
        pop ax
        jae qemm_chain
        push ds
        push cs
        pop ds
        call sm_dispatch
        pop ds
        retf
qemm_chain:
        jmp far [cs:qemm_next]

; EMM386 I/O trap callback (DS=CS on entry, DX=port, CL bit 2: 1=OUT 0=IN, AL=val)
emm386_io_handler:
        push ds
        push cs
        pop ds
        push dx
        call sm_dispatch
        pop dx
        pop ds
        clc
        retf

; ----------------------------------------------------------------------------
; Sound Master I/O dispatcher (DS = CS, DX = port, CL bit 2 = OUT, AL = data)
; ----------------------------------------------------------------------------
sm_dispatch:
        and dx, 0x000F
        test cl, 4
        jz sm_read

        ; ---- OUT write ----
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
        ; Skew-proof Chip 0 Address: data=AL, ctrl=0x05 (PF0=0), 0x0D (SELIN fall), 0x04
        mov dx, [cfg_lpt_port]
        out dx, al
        add dx, 2
        mov al, 0x05
        out dx, al
        mov al, 0x0D
        out dx, al
        in al, dx
        mov al, 0x04
        out dx, al
        jmp .wr_done

.wr_data:
        ; Update shadow AY8930 state before forwarding to LPT
        mov bl, [ay_index]
        cmp bl, 15
        ja .wr_send_data
        xor bh, bh
        cmp bl, 13
        je .wr_r13

        ; Select Bank B offset (+16) if expanded mode and bank bit set
        mov ah, [ay_mode]
        and ah, 0x0E
        cmp ah, 0x0A
        jne .wr_compat_mask
        test byte [ay_mode], 0x01
        jz .wr_store_reg
        add bx, 16
        jmp .wr_store_reg

.wr_compat_mask:
        ; Apply AY-3-8910 compatible register bit masks for accurate readback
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
        sete ch                 ; CH = old_expanded
        mov ah, al
        shr ah, 4
        mov [ay_mode], ah
        and ah, 0x0E
        cmp ah, 0x0A
        sete cl                 ; CL = new_expanded
        cmp ch, cl
        je .r13_store
        ; Mode toggled: clear R0..R12 in Bank A and Bank B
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
        ; Restore original AL from stack for wire write
        pop dx
        pop bx
        pop ax
        push ax
        push bx
        push dx
        mov dx, [cfg_lpt_port]
        out dx, al
        add dx, 2
        mov al, 0x0C            ; PF0=1 (data), PB7=0 (SELIN fall)
        out dx, al
        in al, dx
        mov al, 0x04            ; idle
        out dx, al
        jmp .wr_done

.wr_dac:
        ; Skew-proof Sound Master DAC: data=AL, ctrl=0x05 (PF0=0), 0x01 (INIT fall), 0x04
        mov dx, [cfg_lpt_port]
        out dx, al
        add dx, 2
        mov al, 0x05
        out dx, al
        mov al, 0x01
        out dx, al
        in al, dx
        mov al, 0x04
        out dx, al

.wr_done:
        pop dx
        pop bx
        pop ax
        ret

; ---- IN read (exact 86Box snd_csm.c csm_read behavior) ----
sm_read:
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
        ; Check if expanded Bank B is active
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
        mov al, bl              ; floating bus returns latched index
.rd_done:
        pop bx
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

        ; Check 386+ CPU (try toggling NT/IOPL flags in EFLAGS)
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

        ; Parse command line at PSP:0081h
        call parse_cmdline
        cmp byte [req_mode], MODE_HELP
        jne .scan_amis
        mov dx, msg_usage
        call puts
        mov ax, 0x4C00
        int 0x21

.scan_amis:
        ; Scan AMIS INT 2Dh IDs 0..255 for existing SMLPT or a free ID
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
        ; Compare 16-byte signature at DX:DI with amis_header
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
        mov ax, [es:di + 17]    ; config pointer right after 16+1 byte AMIS header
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

; ---- STATUS ----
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

; ---- UNLOAD ----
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
        cmp byte [es:bx + 1], 1 ; EMM386?
        je .un_emm386
        cmp byte [es:bx + 1], 2 ; QEMM?
        je .un_qemm
        jmp .un_fail

.un_emm386:
        mov si, [es:bx + 6]     ; handle
        mov ax, 0x4A15
        mov bx, 1               ; uninstall virtualization
        stc
        int 0x2F
        jc .un_fail
        jmp .un_unhook

.un_qemm:
        ; Clear port traps on base..base+15
        mov dx, [es:bx + 2]
        mov cx, 16
.q_clrlp:
        push cx
        mov ax, 0x1A0A          ; QPI clear port trap
        call far [es:bx + 8]
        inc dx
        pop cx
        loop .q_clrlp
        ; Unhook QEMM callback if still at head
        mov ax, 0x1A06
        call far [es:bx + 8]    ; ES:DI = current callback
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
        ; Unhook INT 2Dh if SMLPT is at head of chain
        mov ax, 0x352D
        int 0x21                ; ES:BX = current INT 2Dh vector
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
        ; Free resident PSP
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

; ---- LOAD ----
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
        ; Read BIOS LPT base address from 0040:0008 + 2*lpt_idx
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

        ; Patch EMM386 dispatch table ports to cfg_base_port + 0..15
        mov ax, [cfg_base_port]
        mov di, emm386_table
        mov cx, 16
.patch_tbl:
        mov [di], ax
        add di, 4
        inc ax
        loop .patch_tbl

        ; Reset py32vox Mode 8 via LPT (0x00 -> 0x04 idle) and init shadow R15=0xE0
        mov dx, [cfg_lpt_port]
        add dx, 2
        mov al, 0x00
        out dx, al
        in al, dx
        in al, dx
        mov al, 0x04
        out dx, al
        mov byte [ay_regs + 15], 0xE0

        ; Try QEMM first, then EMM386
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

        ; Print active configuration
        push ds
        pop es
        mov bx, cfg_block
        call print_cfg_status

        ; Free environment block to save DOS RAM
        mov ax, [0x002C]
        test ax, ax
        jz .stay
        mov es, ax
        mov ah, 0x49
        int 0x21
        mov word [0x002C], 0
.stay:
        ; Terminate and stay resident (resident_end paragraphs)
        mov dx, resident_end + 15
        shr dx, 4
        mov ax, 0x3100
        int 0x21

; ----------------------------------------------------------------------------
; EMM386 4.46+ setup (CF=0 success, CF=1 fail)
; ----------------------------------------------------------------------------
try_emm386:
        mov ax, 0x3D00
        mov dx, dev_emm386
        int 0x21
        jc .fail
        mov bx, ax
        mov ax, 0x4402          ; IOCTL read version
        mov cx, 2
        mov dx, emm_ver_buf
        mov byte [emm_ver_buf], 2
        int 0x21
        pushf
        mov ah, 0x3E
        int 0x21
        popf
        jc .fail
        ; Check version >= 4.46
        cmp byte [emm_ver_buf], 4
        jb .fail
        ja .ver_ok
        cmp byte [emm_ver_buf + 1], 46
        jb .fail
.ver_ok:
        ; Install I/O virtualization: EDX=(last<<16)|first, CX=16, ES:SI=table, DI=size
        xor edx, edx
        mov dx, [cfg_base_port]
        add dx, 15
        shl edx, 16
        mov dx, [cfg_base_port]
        mov cx, 16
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
        clc
        ret
.fail:
        stc
        ret

; ----------------------------------------------------------------------------
; QEMM 7.03+ setup (CF=0 success, CF=1 fail)
; ----------------------------------------------------------------------------
try_qemm:
        mov ax, 0x3D00
        mov dx, dev_qemm
        int 0x21
        jc .fail
        mov bx, ax
        mov ax, 0x4402          ; IOCTL get QPI entry point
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
        mov ah, 3               ; QPI get version -> BX
        call far [cfg_qpi_entry]
        cmp bx, 0x0703
        jb .fail
        ; Save current I/O callback and install qemm_handler
        mov ax, 0x1A06
        call far [cfg_qpi_entry] ; returns ES:DI
        mov [qemm_next], di
        mov [qemm_next + 2], es
        push cs
        pop es
        mov di, qemm_handler
        mov ax, 0x1A07
        call far [cfg_qpi_entry]
        ; Enable trap for base..base+15
        mov dx, [cfg_base_port]
        mov cx, 16
.trap_lp:
        push cx
        mov ax, 0x1A09
        call far [cfg_qpi_entry]
        inc dx
        pop cx
        loop .trap_lp
        clc
        ret
.fail:
        stc
        ret

; ----------------------------------------------------------------------------
; Command-line parser (supports LPT1..3, 220/240/280/2C0, STATUS, UNLOAD, /?)
; ----------------------------------------------------------------------------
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
        jcxz .tok_end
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

        ; Match token
        mov dx, tok_lpt1
        call streq
        je .set_lpt1
        mov dx, tok_lpt2
        call streq
        je .set_lpt2
        mov dx, tok_lpt3
        call streq
        je .set_lpt3
        mov dx, tok_220
        call streq
        je .set_220
        mov dx, tok_240
        call streq
        je .set_240
        mov dx, tok_280
        call streq
        je .set_280
        mov dx, tok_2c0
        call streq
        je .set_2c0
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
.set_220:    mov word [cfg_base_port], 0x0220
             jmp .skip_ws
.set_240:    mov word [cfg_base_port], 0x0240
             jmp .skip_ws
.set_280:    mov word [cfg_base_port], 0x0280
             jmp .skip_ws
.set_2c0:    mov word [cfg_base_port], 0x02C0
             jmp .skip_ws
.set_status: mov byte [req_mode], MODE_STATUS
             jmp .skip_ws
.set_unload: mov byte [req_mode], MODE_UNLOAD
             jmp .skip_ws
.done:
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

; Print active config from ES:BX
print_cfg_status:
        mov dx, msg_active_1
        call puts
        mov ax, [es:bx + 2]     ; base port
        call put_hex16
        mov dx, msg_active_2
        call puts
        mov dl, [es:bx]         ; lpt_idx
        add dl, '1'
        mov ah, 0x02
        int 0x21
        mov dx, msg_active_3
        call puts
        mov ax, [es:bx + 4]     ; lpt port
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

; Transient strings
dev_emm386:     db 'EMMXXXX0', 0
dev_qemm:       db 'EMMQXXX0', 0

tok_lpt1:       db 'LPT1', 0
tok_lpt2:       db 'LPT2', 0
tok_lpt3:       db 'LPT3', 0
tok_220:        db '220', 0
tok_240:        db '240', 0
tok_280:        db '280', 0
tok_2c0:        db '2C0', 0
tok_status:     db 'STATUS', 0
tok_unload:     db 'UNLOAD', 0
tok_buf:        times 16 db 0

msg_banner:     db 'SMLPT 1.0 - Covox Sound Master TSR for py32vox (Mode 8)', 13, 10, '$'
msg_usage:      db 'Usage: SMLPT [LPT1|LPT2|LPT3] [220|240|280|2C0]', 13, 10
                db '       SMLPT STATUS', 13, 10
                db '       SMLPT UNLOAD', 13, 10, '$'
msg_no386:      db 'Error: 386 or later CPU required.', 13, 10, '$'
msg_no_emm:     db 'Error: Requires EMM386 4.46+ or QEMM 7.03+.', 13, 10, '$'
msg_no_lpt:     db 'Error: Selected LPT port not present.', 13, 10, '$'
msg_no_amis:    db 'Error: No free AMIS multiplex ID.', 13, 10, '$'
msg_already:    db 'SMLPT is already loaded.', 13, 10, '$'
msg_not_loaded: db 'SMLPT is not loaded.', 13, 10, '$'
msg_unloaded:   db 'SMLPT unloaded.', 13, 10, '$'
msg_unload_fail:db 'Error: Could not unload SMLPT.', 13, 10, '$'
msg_active_1:   db 'Active: Sound Master at 0x$'
msg_active_2:   db ' -> LPT$'
msg_active_3:   db ' (0x$'
msg_crlf:       db ')', 13, 10, '$'
