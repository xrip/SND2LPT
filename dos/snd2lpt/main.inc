; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Transient entry point, mode switch, status/unload/list/help, 8086 helpers

REQ_SET    equ 0
REQ_STATUS equ 1
REQ_UNLOAD equ 2
REQ_LIST   equ 3
REQ_HELP   equ 4
REQ_DIAG   equ 5
REQ_PINS   equ 6
REQ_FLASH  equ 7

        extern lpt_probe_
image_modes:    dw 0
chip_modes:     dw 0

req_mode:       db REQ_SET
opt_notsr:      db 0
tsr_end:        dw resident_base_end
user_base_port: dw 0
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
        je .have_dev
        call scan_amis

        cmp byte [req_mode], REQ_STATUS
        jne .not_status
        jmp do_status
.not_status:
        cmp byte [req_mode], REQ_UNLOAD
        jne .not_unload
        jmp do_unload
.not_unload:
        cmp byte [req_mode], REQ_DIAG
        jae .have_dev
        cmp word [dev_entry], 0
        jne .have_dev
        jmp do_help
.have_dev:

        ; Resolve LPT base address unless the user passed ADDRxxx.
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
        jmp exit_err_msg
.port_ok:
        mov [cfg_lpt_port], ax

.port_ready:
        cmp byte [req_mode], REQ_FLASH
        jne .chk_diag
        jmp do_flash
.chk_diag:
        cmp byte [req_mode], REQ_DIAG
        jb .switch
        jmp diagnose
.switch:
        ; Check the board before removing a working TSR.
        mov ax, [cfg_lpt_port]
        call lpt_probe_
        mov [image_modes], ax
        mov [chip_modes], dx
        or dx, dx
        jnz .detected
        mov dx, msg_no_reply
        jmp exit_err_msg
.detected:
        cmp byte [req_mode], REQ_LIST
        jne .check_mode
        jmp do_list
.check_mode:
        mov si, [dev_entry]
        call mode_reason
        jnc .supported
        push dx
        mov al, [si + DEV_ID]
        call print_device
        pop dx
        jmp exit_err_msg
.supported:
        ; Auto-unload any previously installed SND2LPT TSR before switching mode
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
        jmp exit_err_msg

.no_prev_tsr:
        mov si, [dev_entry]
        mov al, [si + DEV_ID]
        mov [cfg_dev_id], al
        mov bl, [si + DEV_PORTS]
        mov [cfg_port_cnt], bl
        mov ax, [user_base_port]
        test ax, ax
        jnz .use_port
        mov ax, [si + DEV_BASE]
.use_port:
        mov [cfg_base_port], ax
        xor bh, bh
        add ax, bx
        mov [cfg_end_port], ax
        mov ax, [si + DEV_DISP]
        mov [cfg_dispatch], ax

        call send_pcvx_mode

        ; Done if DAC mode (port_cnt == 0) or user passed NOTSR
        cmp byte [cfg_port_cnt], 0
        jne .chk_notsr
        jmp exit_ok
.chk_notsr:
        cmp byte [opt_notsr], 0
        je .need_tsr
        jmp exit_ok
.need_tsr:

        ; Install port-trapping TSR (requires 386+ CPU and EMM386 or QEMM)
        call is_386
        jnc .cpu_ok
        mov dx, msg_no386
        jmp exit_ok_msg
.cpu_ok:
        cmp byte [found_free_id], 0
        jne .have_id
        mov dx, msg_no_amis
        jmp exit_err_msg
.have_id:
        ; Enable ENT port 0x200 only for Mode 8 (SID)
        cmp byte [cfg_dev_id], 8
        je .ent_ok
        mov byte [cfg_ent_mode], 0
.ent_ok:
        cmp word [cfg_dispatch], midi_dispatch
        jne .dispatch_table
        mov byte [cfg_mpu], 1
        mov word [tsr_end], resident_end
        mov ax, mpu_state
        mov dx, MPU_INIT
        call mpu401_io_
.dispatch_table:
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
        ; Falling-edge modes (OPL2, OPL3, CMS, SID, AY) -> idle 0x04 (rising only).
        ; Rising-edge modes (TND and all MIDI devices) stay at INIT=0.
        mov al, [cfg_dev_id]
        cmp al, 5
        je .skip_idle
        cmp al, 7
        je .skip_idle
        cmp al, 11
        jae .skip_idle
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
        jmp exit_err_msg

.hook_amis:
        cmp byte [cfg_mpu], 0
        je .set_id
        call mpu_install
.set_id:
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
        mov dx, [tsr_end]
        add dx, 15
        mov cl, 4
        shr dx, cl
        mov ax, 0x3100
        int 0x21

do_status:
        cmp word [res_seg], 0
        jne .loaded
        mov dx, msg_not_loaded
        jmp exit_ok_msg
.loaded:
        mov es, [res_seg]
        mov bx, [res_cfg_off]
        call print_cfg_status
        jmp exit_ok

do_unload:
        cmp word [res_seg], 0
        jne .have_res
        mov dx, msg_not_loaded
        jmp exit_err_msg
.have_res:
        call unload_resident
        jc exit_err_msg
        mov dx, msg_unloaded
        jmp exit_ok_msg

; DS:SI = device row. CF indicates a blocked mode. DX gives the reason.
mode_reason:
        mov cl, [si + DEV_ID]
        mov ax, 1
        shl ax, cl
        mov dx, msg_ready
        test [image_modes], ax
        jnz .done              ; TEST clears carry
        mov dx, msg_other_chip
        test [chip_modes], ax
        jz .blocked
        mov dx, msg_other_image
.blocked:
        stc
.done:
        ret

do_list:
        mov dx, msg_list
        call puts
        mov ax, [cfg_lpt_port]
        call put_hex16
        mov dx, msg_dot_crlf
        call puts
        mov si, dev_table
        mov bl, 0xFF
.row:
        mov di, [si]
        or di, di
        jz exit_ok
        cmp bl, [si + DEV_ID]
        je .next               ; Aliases follow the main name.
        mov bl, [si + DEV_ID]
.name:
        mov dl, [di]
        inc di
        test dl, dl
        jz .label
        mov ah, 2
        int 0x21
        jmp .name
.label:
        mov dl, 9
        mov ah, 2
        int 0x21
        mov dx, [si + DEV_LABEL]
        call puts
        call mode_reason
        call puts
.next:
        add si, DEV_STRIDE
        jmp .row

do_help:
        mov dx, msg_usage
exit_ok_msg:
        call puts
exit_ok:
        mov ax, 0x4C00
        int 0x21
exit_err_msg:
        call puts
        mov ax, 0x4C01
        int 0x21

; Detect 386+ CPU (CF=0 if 386+, CF=1 if 8086/8088/186/286)
; 8086/186 hardwire FLAGS[15:12]=1111b. 286 hardwires 0000b. 386+ writes NT/IOPL.
is_386:
        pushf
        pop bx
        mov ax, bx
        and ax, 0x0FFF          ; try clearing bits 12..15
        push ax
        popf
        pushf
        pop ax
        and ax, 0xF000
        cmp ax, 0xF000          ; all 1s -> 8086/8088/186
        je .not_386
        mov ax, bx
        or ax, 0x7000           ; try setting NT + IOPL (bits 12..14)
        push ax
        popf
        pushf
        pop ax
        test ax, 0x7000         ; all 0s -> 286 real mode
        jz .not_386
        push bx
        popf
        clc
        ret
.not_386:
        push bx
        popf
        stc
        ret

; Scan AMIS INT 2Dh safely (skips on 8086/286 and when IVT vector is NULL)
scan_amis:
        call is_386
        jc .ret_none
        mov ax, 0x352D
        int 0x21
        mov ax, es
        or ax, bx
        jnz .scan_go
        ; Null INT 2Dh vector (0000:0000): ID 0 is free, no AMIS TSR active.
        mov byte [found_free_id], 1
        mov byte [free_amis_id], 0
.ret_none:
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

send_pcvx_mode:
        mov al, [cfg_dev_id]
        call send_pcvx_id
        mov dx, msg_request
        call puts
        mov al, [cfg_dev_id]
        call print_device
        mov dx, msg_lpt
        call puts
        mov ax, [cfg_lpt_port]
        call put_hex16
        mov dx, msg_dot_crlf
        jmp puts

; AL = device ID (0..12 -> code 0x02..0x0E)
send_pcvx_id:
        add al, 2
        and al, 0x1F
        shl al, 1
        or al, 0xC0
        ; Set bit 0 for even parity (x86 PF=1 means even parity)
        test al, al
        jpe .par_ok
        or al, 0x01
.par_ok:
send_pcvx_byte:
        mov dx, [cfg_lpt_port]
        out dx, al
        add dx, 2
        mov al, CONTROL_SEND
        out dx, al
        call delay_2ticks

        ; Clear sequence (STROBE=0 rearms SND2LPT for the next command)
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
