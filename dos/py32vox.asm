; PY32VOX.COM - Universal DOS mode switcher and port-trapping TSR for py32vox
; Assemble: nasm -f bin -Wall -Wno-reloc-abs-word -Werror -o PY32VOX.COM py32vox.asm
;
; Usage:
;   PY32VOX [LPT1|LPT2|LPT3|ADDRxxx] [SET] <DEVICE> [PORTxxx] [ENT] [NOTSR]
;   PY32VOX STATUS
;   PY32VOX UNLOAD
;   PY32VOX LIST
;   PY32VOX HELP
;
; Modes 0..3 (COVOX, STEREO, FTL, DSS) and any mode with NOTSR switch hardware
; only and run on any 8086+ DOS PC without EMM386 or QEMM.
; Modes 4..9 (OPL2, TND, CMS, MIDI UART, SID, AY) also install a ~1.5 KB
; EMM386/QEMM port-trapping TSR and automatically unload any previous instance.

        bits 16
        cpu 8086
        org 0x0100

        jmp main

        cpu 386

; ============================================================================
; Resident data, AMIS INT 2Dh hook, EMM386/QEMM callbacks, and 6 device drivers
; ============================================================================

CONTROL_SEND    equ 0x0E
CONTROL_CLEAR   equ 0x0B

amis_header:
        db 'PY32VOX '           ; 8-byte vendor
        db 'DRIVER  '           ; 8-byte product
        db 0                    ; no description
        dw cfg_block            ; config block offset right after AMIS header

; Fixed-offset resident config block read by STATUS and UNLOAD:
;   +0  cfg_lpt_idx     (0..2=LPT1..3, 0xFF=ADDRxxx)
;   +1  cfg_emm_type    (1=EMM386, 2=QEMM)
;   +2  cfg_dev_id      (4..9)
;   +3  cfg_port_cnt    (1, 2, 16, 32)
;   +4  cfg_base_port   (trapped I/O base)
;   +6  cfg_lpt_port    (LPT data port)
;   +8  cfg_emm_handle  (EMM386 handle)
;   +10 cfg_qpi_entry   (QEMM QPI far pointer)
;   +14 cfg_ent_mode    (1=also trap 0x200 -> 0xA5 for SID ENT)
;   +15 cfg_ent_handle  (second EMM386 handle for 0x200)
;   +17 cfg_dispatch    (near pointer to active device dispatcher)
cfg_block:
cfg_lpt_idx:    db 0
cfg_emm_type:   db 0
cfg_dev_id:     db 0
cfg_port_cnt:   db 0
cfg_base_port:  dw 0
cfg_lpt_port:   dw 0x0378
cfg_emm_handle: dw 0
cfg_qpi_entry:  dd 0
cfg_ent_mode:   db 0
cfg_ent_handle: dw 0
cfg_dispatch:   dw 0

; Device shadow state (only one synth device runs at a time)
opl_addr:       db 0
opl_status:     db 0
cms_detect:     db 0
mpu_uart:       db 0
mpu_ack:        db 0
sid_last_bus:   db 0
sid_v3_flo:     db 0
sid_v3_fhi:     db 0
sid_v3_ctrl:    db 0
sid_osc3:       db 0x37
ay_index:       db 0
ay_mode:        db 0
ay_regs:        times 32 db 0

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

amis_iret:
        iret

amis_retf:
        retf

; EMM386 I/O dispatch table (max 32 ports; patched for cfg_base_port + 0..cnt-1)
        align 2
emm386_table:
%assign p 0
%rep 32
        dw p, emm386_io_handler
%assign p p+1
%endrep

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

; QEMM QPI I/O callback with IISP chain header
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
        je .check_main
        cmp dx, 0x0200
        jne .check_main
        test cl, 4
        jnz .ent_ret
        mov al, 0xA5
.ent_ret:
        retf
.check_main:
        cmp dx, [cs:cfg_base_port]
        jb qemm_chain
        push ax
        mov ax, [cs:cfg_base_port]
        add al, [cs:cfg_port_cnt]
        adc ah, 0
        cmp dx, ax
        pop ax
        jae qemm_chain
        push ds
        push cs
        pop ds
        push dx
        sub dx, [cfg_base_port]
        call word [cfg_dispatch]
        pop dx
        pop ds
        retf
qemm_chain:
        jmp far [cs:qemm_next]

; EMM386 I/O trap callback (DX=port, CL bit 2: 1=OUT 0=IN, AL=data)
emm386_io_handler:
        push ds
        push cs
        pop ds
        push dx
        sub dx, [cfg_base_port]
        call word [cfg_dispatch]
        pop dx
        pop ds
        clc
        retf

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

; ----------------------------------------------------------------------------
; Mode 4: OPL2LPT / AdLib (base+0..1, INIT fall, PF0=0 addr / PF0=1 data)
; ----------------------------------------------------------------------------
opl2_dispatch:
        test cl, 4
        jz .rd
        push ax
        push bx
        push dx
        test dl, dl
        jnz .wr_data
        mov [opl_addr], al
        mov bx, 0x0D09          ; pre 0x0D (PF0=0), fall 0x09 (INIT=0), idle 0x04
        call lpt_write_pulse
        jmp .wr_done
.wr_data:
        cmp byte [opl_addr], 0x04
        jne .send_data
        ; Emulate AdLib Timer 1 / Timer 2 status flags for game card detection
        test al, 0x80
        jz .chk_timers
        mov byte [opl_status], 0
        jmp .send_data
.chk_timers:
        test al, 0x01
        jz .chk_t2
        test al, 0x40
        jnz .chk_t2
        or byte [opl_status], 0xC0
.chk_t2:
        test al, 0x02
        jz .send_data
        test al, 0x20
        jnz .send_data
        or byte [opl_status], 0xA0
.send_data:
        mov bx, 0x0C08          ; pre 0x0C (PF0=1), fall 0x08 (INIT=0), idle 0x04
        call lpt_write_pulse
.wr_done:
        pop dx
        pop bx
        pop ax
        ret
.rd:
        test dl, dl
        jnz .rd_ff
        mov al, [opl_status]
        ret
.rd_ff:
        mov al, 0xFF
        ret

; ----------------------------------------------------------------------------
; Mode 5: TNDLPT / Tandy 3-Voice (base+0, INIT rise with PF0=1, ACK handshake)
; ----------------------------------------------------------------------------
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

; ----------------------------------------------------------------------------
; Mode 6: CMSLPT / Game Blaster (base+0..15, INIT fall + detection latch)
; ----------------------------------------------------------------------------
cms_ctrl_tbl:
        dw 0x0D09               ; +0: Chip 0 data (PF0=0, /CS1=0)
        dw 0x0C08               ; +1: Chip 0 addr (PF0=1, /CS1=0)
        dw 0x0703               ; +2: Chip 1 data (PF0=0, /CS2=0)
        dw 0x0602               ; +3: Chip 1 addr (PF0=1, /CS2=0)

cms_dispatch:
        test cl, 4
        jz .rd
        cmp dl, 3
        jbe .wr_chip
        cmp dl, 6
        je .wr_det
        cmp dl, 7
        je .wr_det
        ret
.wr_det:
        mov [cms_detect], al
        ret
.wr_chip:
        push ax
        push bx
        push dx
        xor dh, dh
        mov bx, dx
        shl bx, 1
        mov bx, [cms_ctrl_tbl + bx]
        call lpt_write_pulse
        pop dx
        pop bx
        pop ax
        ret
.rd:
        cmp dl, 4
        je .rd_7f
        cmp dl, 0x0A
        je .rd_det
        cmp dl, 0x0B
        je .rd_det
        mov al, 0xFF
        ret
.rd_7f:
        mov al, 0x7F
        ret
.rd_det:
        mov al, [cms_detect]
        ret

; ----------------------------------------------------------------------------
; Mode 7: DreamBlaster S2P / MPU-401 UART (base+0..1, INIT rise)
; ----------------------------------------------------------------------------
midi_dispatch:
        test cl, 4
        jz .rd
        push ax
        push dx
        test dl, dl
        jnz .wr_cmd
        ; Port +0: MIDI data byte (INIT rises with PF0=0)
        mov dx, [cfg_lpt_port]
        out dx, al
        add dx, 2
        mov al, 0x01            ; INIT=0, STROBE=0
        out dx, al
        in al, dx
        mov al, 0x05            ; INIT=1, STROBE=0
        out dx, al
        jmp .wr_done
.wr_cmd:
        ; Port +1: MPU-401 command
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
        mov dx, [cfg_lpt_port]
        out dx, al
        add dx, 2
        mov al, 0x00            ; INIT=0, STROBE=1
        out dx, al
        in al, dx
        mov al, 0x04            ; INIT=1, STROBE=1
        out dx, al
.wr_done:
        pop dx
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

; ----------------------------------------------------------------------------
; Mode 8: Innovation SSI-2001 / MOS 6581 SID (base+0..31, SELIN fall)
; ----------------------------------------------------------------------------
sid_dispatch:
        test cl, 4
        jz .rd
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
        push ax
        mov al, dl
        mov bx, 0x050D          ; pre PF0=0, SELIN fall
        call lpt_write_pulse
        pop ax
        mov bx, 0x000C          ; PF0=1, SELIN fall
        call lpt_write_pulse
.wr_done:
        pop dx
        pop bx
        pop ax
        ret
.rd:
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
        mov al, [sid_v3_ctrl]
        test al, 0x08
        jnz .rd_zero
        test al, 0xF0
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

; ----------------------------------------------------------------------------
; Mode 9: Covox Sound Master / AY8930 + DAC (base+0..15, SELIN/INIT fall)
; ----------------------------------------------------------------------------
ay_dispatch:
        test cl, 4
        jz .rd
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
        mov bx, 0x050D          ; pre PF0=0, SELIN fall
        call lpt_write_pulse
        jmp .wr_done
.wr_data:
        mov bl, [ay_index]
        cmp bl, 15
        ja .wr_send_data
        xor bh, bh
        cmp bl, 13
        je .wr_r13
        mov ah, [ay_mode]
        and ah, 0x0E
        cmp ah, 0x0A
        jne .wr_compat_mask
        test byte [ay_mode], 0x01
        jz .wr_store_reg
        add bx, 16
        jmp .wr_store_reg
.wr_compat_mask:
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
        sete ch
        mov ah, al
        shr ah, 4
        mov [ay_mode], ah
        and ah, 0x0E
        cmp ah, 0x0A
        sete cl
        cmp ch, cl
        je .r13_store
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
        pop dx
        pop bx
        pop ax
        push ax
        push bx
        push dx
        mov bx, 0x000C          ; PF0=1, SELIN fall
        call lpt_write_pulse
        jmp .wr_done
.wr_dac:
        mov bx, 0x0501          ; pre PF0=0, INIT fall
        call lpt_write_pulse
.wr_done:
        pop dx
        pop bx
        pop ax
        ret
.rd:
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
        mov al, bl
.rd_done:
        pop bx
        ret

        align 16
resident_end:

        cpu 8086

; ============================================================================
; Transient code (discarded on TSR stay; 8086-safe until 386 check passes)
; ============================================================================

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

; ----------------------------------------------------------------------------
; 8086-safe helpers: CPU check, AMIS scan, picovox mode switch, timer delay
; ----------------------------------------------------------------------------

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

; ----------------------------------------------------------------------------
; EMM386 / QEMM installation and unload (386+ only)
; ----------------------------------------------------------------------------
        cpu 386

; Unload resident instance at [res_seg]:[res_cfg_off]. CF=0 ok, CF=1 fail.
unload_resident:
        mov es, [res_seg]
        mov bx, [res_cfg_off]
        cmp byte [es:bx + 1], 1
        je .un_emm386
        cmp byte [es:bx + 1], 2
        je .un_qemm
        stc
        ret

.un_emm386:
        cmp byte [es:bx + 14], 0
        je .un_emm_main
        push bx
        mov si, [es:bx + 15]    ; optional ENT handle
        mov ax, 0x4A15
        mov bx, 1
        stc
        int 0x2F
        pop bx
.un_emm_main:
        mov si, [es:bx + 8]     ; main EMM386 handle
        mov ax, 0x4A15
        mov bx, 1
        stc
        int 0x2F
        jc .fail
        jmp .un_unhook

.un_qemm:
        cmp byte [es:bx + 14], 0
        je .q_clr_main
        mov dx, 0x0200
        mov ax, 0x1A0A
        call far [es:bx + 10]
.q_clr_main:
        mov dx, [es:bx + 4]     ; cfg_base_port
        xor cx, cx
        mov cl, [es:bx + 3]     ; cfg_port_cnt
.q_clrlp:
        push cx
        mov ax, 0x1A0A
        call far [es:bx + 10]
        inc dx
        pop cx
        loop .q_clrlp
        mov ax, 0x1A06
        call far [es:bx + 10]
        mov ax, es
        cmp ax, [res_seg]
        jne .fail
        mov es, [res_seg]
        mov di, [es:qemm_next]
        mov ax, [es:qemm_next + 2]
        push es
        mov es, ax
        mov bx, [res_cfg_off]
        push ds
        mov ds, [res_seg]
        mov ax, 0x1A07
        call far [ds:bx + 10]
        pop ds
        pop es

.un_unhook:
        mov ax, 0x352D
        int 0x21
        mov ax, es
        cmp ax, [res_seg]
        jne .fail
        cmp bx, amis_handler
        jne .fail
        push ds
        mov ds, [res_seg]
        mov dx, [amis_next]
        mov ax, [amis_next + 2]
        ; Restore 0000:0000 if we installed over an unhooked IVT entry
        cmp ax, [cs:res_seg]
        jne .rest_2d
        cmp dx, amis_iret
        jne .rest_2d
        xor ax, ax
        xor dx, dx
.rest_2d:
        mov ds, ax
        mov ax, 0x252D
        int 0x21
        pop ds

        mov es, [res_seg]
        mov ah, 0x49
        int 0x21
        push ds
        pop es
        clc
        ret
.fail:
        push ds
        pop es
        stc
        ret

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
        xor ax, ax
        mov al, [cfg_port_cnt]
        dec ax
        add dx, ax
        shl edx, 16
        mov dx, [cfg_base_port]
        xor cx, cx
        mov cl, [cfg_port_cnt]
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
        xor cx, cx
        mov cl, [cfg_port_cnt]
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

; ----------------------------------------------------------------------------
; Command-line parser (8086-safe)
; ----------------------------------------------------------------------------
        cpu 8086

parse_cmdline:
        mov si, 0x0081
        mov cl, [0x0080]
        xor ch, ch
.skip_ws:
        test cx, cx
        jnz .ws_ch
        ret
.ws_ch:
        mov al, [si]
        cmp al, ' '
        je .next_ws
        cmp al, 9
        je .next_ws
        cmp al, 13
        jne .tok
        ret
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

        mov dx, tok_set
        call streq
        je .skip_ws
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
        jmp short .chk_addr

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
        cmp byte [tok_buf], 'A'
        jne .chk_port_pfx
        cmp byte [tok_buf + 1], 'D'
        jne .chk_port_pfx
        cmp byte [tok_buf + 2], 'D'
        jne .chk_port_pfx
        cmp byte [tok_buf + 3], 'R'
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
        cmp byte [tok_buf], 'P'
        jne .match_dev
        cmp byte [tok_buf + 1], 'O'
        jne .match_dev
        cmp byte [tok_buf + 2], 'R'
        jne .match_dev
        cmp byte [tok_buf + 3], 'T'
        jne .match_dev
        push si
        mov si, tok_buf + 4
        call parse_hex16
        pop si
        jc .set_help
        mov [user_base_port], ax
        mov byte [opt_has_port], 1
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
        add si, 10
        jmp .dev_lp
.dev_hit:
        mov [dev_entry], si
        mov byte [dev_found], 1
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
        mov byte [opt_has_port], 1
        jmp .skip_ws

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
        ; Look up display label by cfg_dev_id ([es:bx + 2])
        mov al, [es:bx + 2]
        mov si, dev_table
.find_lbl:
        mov dx, [si]
        test dx, dx
        jz .lbl_done
        cmp [si + 2], al
        je .lbl_hit
        add si, 10
        jmp .find_lbl
.lbl_hit:
        mov dx, [si + 8]
        call puts
.lbl_done:
        mov dx, msg_tsr_2
        call puts
        mov ax, [es:bx + 4]     ; cfg_base_port
        call put_hex16
        mov cl, [es:bx + 3]     ; cfg_port_cnt
        cmp cl, 1
        jbe .no_range
        mov dl, '-'
        mov ah, 0x02
        int 0x21
        mov ax, [es:bx + 4]
        xor ch, ch
        dec cx
        add ax, cx
        call put_hex16
.no_range:
        cmp byte [es:bx + 14], 0
        je .no_ent
        mov dx, msg_tsr_ent
        call puts
.no_ent:
        mov dx, msg_tsr_3
        call puts
        mov ax, [es:bx + 6]     ; cfg_lpt_port
        call put_hex16
        mov dx, msg_tsr_emm
        cmp byte [es:bx + 1], 1
        je .p_mgr
        mov dx, msg_tsr_qemm
.p_mgr:
        call puts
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
; Tables and messages (transient)
; ============================================================================

dev_emm386:     db 'EMMXXXX0', 0
dev_qemm:       db 'EMMQXXX0', 0

tok_set:        db 'SET', 0
tok_list:       db 'LIST', 0
tok_help:       db 'HELP', 0
tok_status:     db 'STATUS', 0
tok_unload:     db 'UNLOAD', 0
tok_notsr:      db 'NOTSR', 0
tok_ent:        db 'ENT', 0
tok_lpt1:       db 'LPT1', 0
tok_lpt2:       db 'LPT2', 0
tok_lpt3:       db 'LPT3', 0
tok_buf:        times 16 db 0

; 10-byte entries:
;   +0 dw name_ptr, +2 db dev_id, +3 db port_cnt,
;   +4 dw default_port, +6 dw dispatch_ptr, +8 dw label_ptr
dev_table:
        dw dn_covox
        db 0, 0
        dw 0, 0, lbl_covox
        dw dn_stereo
        db 1, 0
        dw 0, 0, lbl_stereo
        dw dn_ftl
        db 2, 0
        dw 0, 0, lbl_ftl
        dw dn_dss
        db 3, 0
        dw 0, 0, lbl_dss
        dw dn_opl2
        db 4, 2
        dw 0x0388, opl2_dispatch, lbl_opl2
        dw dn_tnd
        db 5, 1
        dw 0x00C0, tnd_dispatch, lbl_tnd
        dw dn_tandy
        db 5, 1
        dw 0x00C0, tnd_dispatch, lbl_tnd
        dw dn_cms
        db 6, 16
        dw 0x0220, cms_dispatch, lbl_cms
        dw dn_midi
        db 7, 2
        dw 0x0330, midi_dispatch, lbl_midi
        dw dn_s2p
        db 7, 2
        dw 0x0330, midi_dispatch, lbl_midi
        dw dn_sid
        db 8, 32
        dw 0x0280, sid_dispatch, lbl_sid
        dw dn_ssi
        db 8, 32
        dw 0x0280, sid_dispatch, lbl_sid
        dw dn_ay
        db 9, 16
        dw 0x0220, ay_dispatch, lbl_ay
        dw dn_csm
        db 9, 16
        dw 0x0220, ay_dispatch, lbl_ay
        dw dn_sm
        db 9, 16
        dw 0x0220, ay_dispatch, lbl_ay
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
lbl_midi:       db '7: DreamBlaster S2P (GM MIDI UART)$'
lbl_sid:        db '8: Innovation SSI-2001 (MOS 6581 SID)$'
lbl_ay:         db '9: Covox Sound Master / Dual AY8930$'

msg_ok_1:         db 'py32vox switched to mode $'
msg_ok_2:         db ' on LPT 0x$'
msg_dot_crlf:     db '.', 13, 10, '$'
msg_tsr_1:        db 'TSR active: $'
msg_tsr_2:        db ' at 0x$'
msg_tsr_ent:      db ' + 0x0200$'
msg_tsr_3:        db ' -> LPT 0x$'
msg_tsr_emm:      db ' (EMM386)', 13, 10, '$'
msg_tsr_qemm:     db ' (QEMM)', 13, 10, '$'
msg_prev_unloaded:db 'Unloaded previous PY32VOX TSR.', 13, 10, '$'
msg_unloaded:     db 'PY32VOX TSR unloaded.', 13, 10, '$'
msg_not_loaded:   db 'PY32VOX TSR is not loaded.', 13, 10, '$'
msg_unload_fail:  db 'Error: Could not unload PY32VOX TSR.', 13, 10, '$'
msg_no_lpt:       db 'Error: Selected LPT port not present.', 13, 10, '$'
msg_no386:        db 'Error: TSR requires 386+ CPU (use NOTSR for mode switch only).', 13, 10, '$'
msg_no_emm:       db 'Error: TSR requires EMM386 4.46+ or QEMM 7.03+ (use NOTSR for mode only).', 13, 10, '$'
msg_no_amis:      db 'Error: No free AMIS multiplex ID.', 13, 10, '$'

msg_usage:      db 'PY32VOX 2.0 - Mode switcher and port-trapping TSR for py32vox (modes 0..9)', 13, 10
                db 'Usage: PY32VOX [LPT1|LPT2|LPT3|ADDRxxx] [SET] <DEVICE> [PORTxxx] [ENT] [NOTSR]', 13, 10
                db '       PY32VOX STATUS | UNLOAD | LIST | HELP', 13, 10
                db 'Examples: PY32VOX OPL2             PY32VOX SID 280 ENT', 13, 10
                db '          PY32VOX MIDI NOTSR       PY32VOX LPT1 AY 220', 13, 10, '$'

msg_list:       db 'Supported py32vox devices:', 13, 10
                db '  COVOX       - Mode 0: Covox Speech Thing (direct LPT)', 13, 10
                db '  STEREO      - Mode 1: Stereo-On-1 (direct LPT)', 13, 10
                db '  FTL         - Mode 2: FTL Sound Adapter (direct LPT)', 13, 10
                db '  DSS         - Mode 3: Disney Sound Source (direct LPT)', 13, 10
                db '  OPL2        - Mode 4: AdLib / OPL2LPT (TSR 0x388-0x389)', 13, 10
                db '  TND (TANDY) - Mode 5: Tandy 3-Voice / TNDLPT (TSR 0x0C0)', 13, 10
                db '  CMS         - Mode 6: Game Blaster / CMSLPT (TSR 0x220-0x22F)', 13, 10
                db '  MIDI (S2P)  - Mode 7: GM MIDI UART / S2P (TSR 0x330-0x331)', 13, 10
                db '  SID (SSI)   - Mode 8: Innovation SSI-2001 (TSR 0x280-0x29F, +ENT 0x200)', 13, 10
                db '  AY (CSM/SM) - Mode 9: Covox Sound Master (TSR 0x220-0x22F)', 13, 10, '$'
