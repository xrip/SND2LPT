; Transient entry point, mode switch, status/unload/list/help, 8086 helpers

REQ_SET    equ 0
REQ_STATUS equ 1
REQ_UNLOAD equ 2
REQ_LIST   equ 3
REQ_HELP   equ 4

req_mode:       db REQ_SET
opt_notsr:      db 0
opt_has_port:   db 0
user_base_port: dw 0
dev_found:      db 0
dev_entry:      dw 0
found_free_id:  db 0
free_amis_id:   db 0
res_amis_id:    db 0
res_seg:        dw 0
res_cfg_off:    dw 0
qpi_buf:        dd 0
emm_ver_buf:    db 2, 0

main:
        call parse_cmdline

        cmp byte [req_mode], REQ_HELP
        jne .not_help
        jmp do_help
.not_help:
        cmp byte [req_mode], REQ_LIST
        jne .not_list
        jmp do_list
.not_list:
        call scan_amis

        cmp byte [req_mode], REQ_STATUS
        jne .not_status
        jmp do_status
.not_status:
        cmp byte [req_mode], REQ_UNLOAD
        jne .not_unload
        jmp do_unload
.not_unload:
        cmp byte [dev_found], 0
        jne .have_dev
        jmp do_help
.have_dev:

        ; Resolve LPT base address unless ADDRxxx was given
        cmp byte [cfg_lpt_idx], 0xFF
        je .port_ready
        xor ax, ax
        mov es, ax
        mov bl, [cfg_lpt_idx]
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
        mov [cfg_lpt_port], ax

.port_ready:
        ; Auto-unload any previously installed PY32VOX TSR before switching mode
        cmp word [res_seg], 0
        je .no_prev_tsr
        call unload_resident
        jc .unload_err
        mov al, [res_amis_id]
        mov [free_amis_id], al
        mov byte [found_free_id], 1
        mov word [res_seg], 0
        mov dx, msg_prev_unloaded
        call puts
        jmp .no_prev_tsr
.unload_err:
        mov dx, msg_unload_fail
        call puts
        mov ax, 0x4C01
        int 0x21

.no_prev_tsr:
        ; Populate selected device parameters from dev_table entry
        mov si, [dev_entry]
        mov al, [si + 2]        ; device id (0..9)
        mov [cfg_dev_id], al
        mov bl, [si + 3]        ; port count (0 for DAC modes)
        mov [cfg_port_cnt], bl
        mov ax, [si + 4]        ; default I/O base port
        cmp byte [opt_has_port], 0
        je .use_def_port
        mov ax, [user_base_port]
.use_def_port:
        mov [cfg_base_port], ax
        mov ax, [si + 6]        ; near dispatcher pointer
        mov [cfg_dispatch], ax

        ; Switch py32vox hardware mode over LPT (works on 8086+)
        call send_pcvx_mode

        ; Print mode switch confirmation
        mov dx, msg_ok_1
        call puts
        mov si, [dev_entry]
        mov dx, [si + 8]        ; display label
        call puts
        mov dx, msg_ok_2
        call puts
        mov ax, [cfg_lpt_port]
        call put_hex16
        mov dx, msg_dot_crlf
        call puts

        ; Done if DAC mode (port_cnt == 0) or user passed NOTSR
        cmp byte [cfg_port_cnt], 0
        jne .chk_notsr
        jmp .exit_ok
.chk_notsr:
        cmp byte [opt_notsr], 0
        je .need_tsr
        jmp .exit_ok
.need_tsr:

        ; Install port-trapping TSR (requires 386+ CPU and EMM386 or QEMM)
        call is_386
        jnc .cpu_ok
        mov dx, msg_no386
        call puts
        mov ax, 0x4C01
        int 0x21
.cpu_ok:
        cmp byte [found_free_id], 0
        jne .have_id
        mov dx, msg_no_amis
        call puts
        mov ax, 0x4C01
        int 0x21
.have_id:
        ; Enable ENT port 0x200 only for Mode 8 (SID)
        cmp byte [cfg_dev_id], 8
        je .ent_ok
        mov byte [cfg_ent_mode], 0
.ent_ok:
        ; Patch EMM386 dispatch table for cfg_base_port .. cfg_base_port+cnt-1
        mov ax, [cfg_base_port]
        mov di, emm386_table
        xor cx, cx
        mov cl, [cfg_port_cnt]
.patch_tbl:
        mov [di], ax
        add di, 4
        inc ax
        loop .patch_tbl

        ; Park LPT control port safely for the selected synth edge polarity:
        ; Falling-edge modes (4=OPL2, 6=CMS, 8=SID, 9=AY) -> idle 0x04 (rising only).
        ; Rising-edge modes (5=TND, 7=MIDI) -> stay at INIT=0 (no spurious edge).
        mov al, [cfg_dev_id]
        cmp al, 5
        je .skip_idle
        cmp al, 7
        je .skip_idle
        mov dx, [cfg_lpt_port]
        add dx, 2
        mov al, 0x04
        out dx, al
.skip_idle:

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
        mov ax, es
        or ax, bx
        jnz .chain_prev
        mov word [amis_next], amis_iret
        mov word [amis_next + 2], cs
        jmp .set_2d
.chain_prev:
        mov [amis_next], bx
        mov [amis_next + 2], es
.set_2d:
        mov dx, amis_handler
        mov ax, 0x252D
        int 0x21

        push ds
        pop es
        mov bx, cfg_block
        call print_cfg_status

        ; Free environment block before staying resident
        mov ax, [0x002C]
        test ax, ax
        jz .stay
        mov es, ax
        mov ah, 0x49
        int 0x21
        mov word [0x002C], 0
.stay:
        mov dx, resident_end + 15
        mov cl, 4
        shr dx, cl
        mov ax, 0x3100
        int 0x21

.exit_ok:
        mov ax, 0x4C00
        int 0x21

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
        call unload_resident
        jc .fail
        mov dx, msg_unloaded
        call puts
        mov ax, 0x4C00
        int 0x21
.fail:
        mov dx, msg_unload_fail
        call puts
        mov ax, 0x4C01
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

; CF=0 if 386+, CF=1 if 8086/286
is_386:
        pushf
        pop ax
        mov bx, ax
        or ax, 0x3000           ; IOPL bits writable only on 386+ in real/V86 mode
        push ax
        popf
        pushf
        pop ax
        push bx
        popf
        test ax, 0x3000
        jnz .ok
        stc
        ret
.ok:
        clc
        ret

; Scan AMIS INT 2Dh safely (checks for NULL IVT vector first)
scan_amis:
        mov ax, 0x352D
        int 0x21
        mov ax, es
        or ax, bx
        jnz .scan_go
        ; INT 2Dh is unhooked (0000:0000): ID 0 is free and no TSR is loaded
        mov byte [found_free_id], 1
        mov byte [free_amis_id], 0
        push ds
        pop es
        ret
.scan_go:
        xor cx, cx
.lp:
        push cx
        mov ah, cl
        xor al, al
        int 0x2D
        pop cx
        cmp al, 0x00
        je .free
        cmp al, 0xFF
        jne .next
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
        jne .next
        mov [res_seg], dx
        mov [res_amis_id], cl
        mov es, dx
        mov ax, [es:di + 17]
        mov [res_cfg_off], ax
        jmp .done
.free:
        cmp byte [found_free_id], 0
        jne .next
        mov byte [found_free_id], 1
        mov [free_amis_id], cl
.next:
        inc cl
        jnz .lp
.done:
        push ds
        pop es
        ret

; Send picovox mode byte for cfg_dev_id (0..9 -> code 0x02..0x0B)
send_pcvx_mode:
        mov al, [cfg_dev_id]
        add al, 2
        and al, 0x1F
        shl al, 1
        or al, 0xC0
        ; Set bit 0 for even parity (x86 PF=1 means even parity)
        test al, al
        jpe .par_ok
        or al, 0x01
.par_ok:
        mov dx, [cfg_lpt_port]
        out dx, al
        add dx, 2
        mov al, CONTROL_SEND
        out dx, al
        call delay_2ticks

        ; Clear sequence (STROBE=0 rearms py32vox for the next command)
        mov dx, [cfg_lpt_port]
        xor al, al
        out dx, al
        add dx, 2
        mov al, CONTROL_CLEAR
        out dx, al
        call delay_2ticks
        ret

; Wait 2 BIOS timer ticks (~55..110 ms)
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
