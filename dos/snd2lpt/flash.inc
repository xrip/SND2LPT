; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Transient LPT firmware flasher for CH32V003, PY32F003 and RP2040 (8086-safe, VOXF v1).
; Usage: SND2LPT [LPT1|LPT2|LPT3|ADDRxxx] FLASH <FILE.BIN>

FL_CTRL_CLK0    equ 0x0B        ; STROBE=0, AUTOFEED=0, INIT=0, SELIN=0
FL_CTRL_CLK1    equ 0x0F        ; STROBE=0, AUTOFEED=0, INIT=1, SELIN=0
FL_ACK_BIT      equ 0x40        ; Status port bit 6 (non-inverted)
FL_TIMEOUT      equ 19          ; ~1.0 s in 18.2 Hz BIOS timer ticks
FL_GO_TIMEOUT   equ 182         ; ~10 s: RP2040 writes the complete image after 'GO'

FL_CHIP_PY32    equ 0x32
FL_CHIP_CH32    equ 0x33
FL_CHIP_RP2040  equ 0x40
FL_ST_OK        equ 0x5A
FL_ST_BAD_CSUM  equ 0xE1
FL_ST_BAD_WRITE equ 0xE2

do_flash:
        ; Auto-unload any active SND2LPT TSR before using the LPT port.
        cmp word [res_seg], 0
        je .no_tsr
        call unload_resident
        jnc .tsr_gone
        jmp exit_err_msg
.tsr_gone:
        mov word [res_seg], 0
        mov dx, msg_prev_unloaded
        call puts
.no_tsr:
        cmp byte [flash_path], 0
        jne .open_file
        mov dx, msg_fl_nofile
        jmp exit_err_msg

.open_file:
        mov ax, 0x3D00
        mov dx, flash_path
        int 0x21
        jnc .opened
        mov dx, msg_fl_open
        jmp exit_err_msg
.opened:
        mov [fl_handle], ax

        ; Measure file size via LSEEK to end (DX:AX).
        mov bx, ax
        mov ax, 0x4202
        xor cx, cx
        xor dx, dx
        int 0x21
        mov [fl_size_lo], ax
        mov [fl_size_hi], dx

        ; Reject 0-byte or > 64 KB files.
        cmp dx, 1
        ja .bad_size
        je .chk_64k
        test ax, ax
        jnz .size_ok
        jmp .bad_size
.chk_64k:
        test ax, ax
        jz .size_ok
.bad_size:
        mov dx, msg_fl_size
        jmp .fail_close

.size_ok:
        ; Seek to start and read first 4 bytes for architecture validation.
        mov ax, 0x4200
        xor cx, cx
        xor dx, dx
        int 0x21
        mov ah, 0x3F
        mov cx, 4
        mov dx, fl_hdr4
        int 0x21
        cmp ax, 4
        jne .bad_size

        ; Rewind to offset 0 before streaming pages.
        mov ax, 0x4200
        xor cx, cx
        xor dx, dx
        int 0x21

        ; Send PCVX flash-entry trigger (0xED) and wait for bootloader/RAM init.
        mov al, 0xED
        call send_pcvx_byte

        ; Park CLK=0 and wait until MCU drives ACK=0.
        mov dx, [cfg_lpt_port]
        add dx, 2
        mov al, FL_CTRL_CLK0
        out dx, al
        mov byte [fl_clk], 0
        xor ah, ah
        call flash_wait_ack
        jnc .ack_idle
        mov dx, msg_fl_sync
        jmp .fail_close

.ack_idle:
        ; Send 4-byte "VOXF" magic key.
        mov si, fl_magic
        mov cx, 4
.magic_lp:
        lodsb
        call flash_send_byte
        jc .sync_err
        loop .magic_lp
        jmp .magic_ok
.sync_err:
        mov dx, msg_fl_sync
        jmp .fail_close

.magic_ok:
        ; Read 4-byte device info: chip_id, page_shift, max_kb, xor_check.
        call flash_recv_byte
        mov [fl_chip_id], al
        mov bl, al
        call flash_recv_byte
        mov [fl_page_shift], al
        xor bl, al
        call flash_recv_byte
        xor bl, al
        xor bl, 0xA5
        call flash_recv_byte
        cmp al, bl
        je .info_ok
.bad_info:
        mov dx, msg_fl_badinfo
        jmp .fail_close

.info_ok:
        mov al, [fl_chip_id]
        cmp al, FL_CHIP_CH32
        je .is_ch32
        cmp al, FL_CHIP_PY32
        je .is_py32
        cmp al, FL_CHIP_RP2040
        je .is_rp2040
        mov dx, msg_fl_unknown
        jmp .fail_close

.is_ch32:
        cmp byte [fl_page_shift], 6
        jne .bad_info
        mov dx, msg_fl_ch32
        call puts
        mov ax, [cfg_lpt_port]
        call put_hex16
        ; Reject > 16 KB or non-RISC-V firmware (first word must be JAL opcode 0x6F).
        cmp word [fl_size_hi], 0
        jne .too_big
        cmp word [fl_size_lo], 16384
        ja .too_big
        mov al, [fl_hdr4]
        and al, 0x7F
        cmp al, 0x6F
        jne .wrong_arch
        jmp .arch_ok

.is_py32:
        cmp byte [fl_page_shift], 7
        jne .bad_info
        mov dx, msg_fl_py32
        call puts
        mov ax, [cfg_lpt_port]
        call put_hex16
        ; Reject non-ARM-Cortex-M0+ firmware (initial SP must be in SRAM 0x20xxxxxx).
        cmp byte [fl_hdr4 + 3], 0x20
        jne .wrong_arch
        jmp .arch_ok

.is_rp2040:
        cmp byte [fl_page_shift], 7
        jne .bad_info
        mov dx, msg_fl_rp2040
        call puts
        mov ax, [cfg_lpt_port]
        call put_hex16
        ; An RP2040 image starts with the second-stage boot code (PUSH {LR}).
        cmp word [fl_hdr4], 0xB500
        jne .wrong_arch
        jmp .arch_ok

.too_big:
        mov dx, msg_fl_toobig
        jmp .fail_close
.wrong_arch:
        mov dx, msg_fl_arch
        jmp .fail_close

.arch_ok:
        mov dx, msg_fl_prog
        call puts

        ; Compute page_size = 1 << fl_page_shift and total_pages = ceil(size / page_size).
        mov cl, [fl_page_shift]
        mov ax, 1
        shl ax, cl
        mov [fl_page_size], ax

        dec ax
        mov dx, [fl_size_hi]
        add ax, [fl_size_lo]
        adc dx, 0
        mov cl, [fl_page_shift]
        xor ch, ch
.shr_lp:
        shr dx, 1
        rcr ax, 1
        loop .shr_lp
        mov [fl_total_pages], ax
        mov word [fl_cur_page], 0

.page_loop:
        mov ax, [fl_cur_page]
        cmp ax, [fl_total_pages]
        jae .all_pages_done

        ; Fill page buffer with 0xFF (erased Flash value) before reading file chunk.
        push ds
        pop es
        mov di, fl_page_buf
        mov cx, [fl_page_size]
        mov al, 0xFF
        rep stosb

        mov ah, 0x3F
        mov bx, [fl_handle]
        mov cx, [fl_page_size]
        mov dx, fl_page_buf
        int 0x21
        jnc .read_ok
        mov dx, msg_fl_read
        jmp .fail_close
.read_ok:
        ; Precompute XOR and ADD checksums over (page_lo, page_hi, page_buf[]).
        mov ax, [fl_cur_page]
        mov dl, al
        xor dl, ah              ; DL = xsum
        mov dh, al
        add dh, ah              ; DH = asum
        mov si, fl_page_buf
        mov cx, [fl_page_size]
.csum_lp:
        lodsb
        xor dl, al
        add dh, al
        loop .csum_lp
        mov [fl_xsum], dl
        mov [fl_asum], dh

        mov byte [fl_retries], 3
.retry_page:
        mov byte [fl_clk], 0
        mov al, 'P'
        call flash_send_byte
        jc .io_err
        mov al, [fl_cur_page]
        call flash_send_byte
        jc .io_err
        mov al, [fl_cur_page + 1]
        call flash_send_byte
        jc .io_err
        xor al, al
        call flash_send_byte
        jc .io_err

        mov si, fl_page_buf
        mov cx, [fl_page_size]
.data_lp:
        lodsb
        call flash_send_byte
        jc .io_err
        loop .data_lp

        mov al, [fl_xsum]
        call flash_send_byte
        jc .io_err
        mov al, [fl_asum]
        call flash_send_byte
        jc .io_err

        call flash_recv_byte
        cmp al, FL_ST_OK
        je .page_ok
        cmp al, FL_ST_BAD_CSUM
        jne .verify_err
        dec byte [fl_retries]
        jnz .retry_page
.verify_err:
        mov dx, msg_fl_verify
        call puts
        mov ax, [fl_cur_page]
        call put_hex16
        mov dx, msg_dot_crlf
        jmp .fail_close
.io_err:
        mov dx, msg_fl_timeout
        jmp .fail_close

.page_ok:
        inc word [fl_cur_page]
        test word [fl_cur_page], 7
        jnz .page_loop
        mov dl, '.'
        mov ah, 0x02
        int 0x21
        jmp .page_loop

.all_pages_done:
        ; Send reboot command ('G', 'O') and wait for confirmation status byte.
        mov byte [fl_clk], 0
        mov al, 'G'
        call flash_send_byte
        jc .io_err
        mov word [fl_timeout], FL_GO_TIMEOUT
        mov al, 'O'
        call flash_send_byte
        jc .io_err
        call flash_recv_byte
        cmp al, FL_ST_OK
        je .restart_ok
        mov dx, msg_fl_restart
        cmp al, FL_ST_BAD_WRITE
        jne .fail_close
        mov dx, msg_fl_write
        jmp .fail_close
.restart_ok:
        mov ah, 0x3E
        mov bx, [fl_handle]
        int 0x21
        mov dx, msg_fl_done
        jmp exit_ok_msg

.fail_close:
        push dx
        mov ah, 0x3E
        mov bx, [fl_handle]
        int 0x21
        pop dx
        jmp exit_err_msg

; Send one byte in AL via 2-phase INIT/ACK toggle handshake. CF=0 ok, CF=1 timeout.
flash_send_byte:
        push dx
        mov dx, [cfg_lpt_port]
        out dx, al
        xor byte [fl_clk], 1
        mov al, FL_CTRL_CLK0
        xor ah, ah
        cmp byte [fl_clk], 0
        je .drive
        mov al, FL_CTRL_CLK1
        mov ah, FL_ACK_BIT
.drive:
        add dx, 2
        out dx, al
        pop dx
        jmp flash_wait_ack

; Wait until LPT status ACK bit equals AH (0 or FL_ACK_BIT). CF=0 ok, CF=1 timeout.
flash_wait_ack:
        push bx
        push cx
        push dx
        push es
        xor bx, bx
        mov es, bx
        mov bx, [es:0x046C]
        mov dx, [cfg_lpt_port]
        inc dx
.poll:
        in al, dx
        and al, FL_ACK_BIT
        cmp al, ah
        je .ok
        mov cx, [es:0x046C]
        sub cx, bx
        cmp cx, [fl_timeout]
        jb .poll
        stc
        jmp .done
.ok:
        clc
.done:
        pop es
        pop dx
        pop cx
        pop bx
        ret

; Receive one byte from MCU on ACK (LSB-first, clocked by INIT pulses) -> AL.
flash_recv_byte:
        push bx
        push cx
        push dx
        xor bl, bl
        mov bh, 1
        mov cx, 8
        mov dx, [cfg_lpt_port]
        add dx, 2
.bit_lp:
        mov al, FL_CTRL_CLK1
        out dx, al
        dec dx                  ; DX = STATUS
        push cx
        mov cx, 64              ; ~64 us ISA I/O settle delay
.d1:
        in al, dx
        loop .d1
        pop cx
        test al, FL_ACK_BIT
        jz .bit_zero
        or bl, bh
.bit_zero:
        inc dx                  ; DX = CONTROL
        mov al, FL_CTRL_CLK0
        out dx, al
        dec dx                  ; DX = STATUS
        push cx
        mov cx, 32              ; ~32 us low settle delay
.d0:
        in al, dx
        loop .d0
        pop cx
        inc dx                  ; DX = CONTROL
        shl bh, 1
        loop .bit_lp
        mov byte [fl_clk], 0
        mov al, bl
        pop dx
        pop cx
        pop bx
        ret

; ---- Flasher transient data ----
fl_magic:       db 'VOXF'
flash_path:     times 64 db 0
fl_handle:      dw 0
fl_size_lo:     dw 0
fl_size_hi:     dw 0
fl_hdr4:        db 0, 0, 0, 0
fl_clk:         db 0
fl_timeout:     dw FL_TIMEOUT
fl_chip_id:     db 0
fl_page_shift:  db 0
fl_page_size:   dw 0
fl_total_pages: dw 0
fl_cur_page:    dw 0
fl_xsum:        db 0
fl_asum:        db 0
fl_retries:     db 0
fl_page_buf:    times 128 db 0

msg_fl_nofile:  db 'Error: Missing firmware filename. Usage: SND2LPT FLASH <FILE.BIN>', 13, 10, '$'
msg_fl_open:    db 'Error: Cannot open firmware file.', 13, 10, '$'
msg_fl_size:    db 'Error: Firmware file must be 1..65536 bytes.', 13, 10, '$'
msg_fl_sync:    db 'Error: No LPT loader reply. Check port, cable and firmware.', 13, 10, '$'
msg_fl_badinfo: db 'Error: Invalid device information from MCU.', 13, 10, '$'
msg_fl_unknown: db 'Error: Unknown target MCU ID.', 13, 10, '$'
msg_fl_ch32:    db 'Detected CH32V003 (16 KB, 64B pages) on LPT 0x$'
msg_fl_py32:    db 'Detected PY32F003 (64 KB, 128B pages) on LPT 0x$'
msg_fl_rp2040:  db 'Detected RP2040 (64 KB image limit) on LPT 0x$'
msg_fl_toobig:  db 13, 10, 'Error: Firmware file exceeds CH32V003 16 KB Flash limit.', 13, 10, '$'
msg_fl_arch:    db 13, 10, 'Error: Firmware architecture does not match detected MCU.', 13, 10, '$'
msg_fl_prog:    db '. Flashing$'
msg_fl_read:    db 13, 10, 'Error: Failed to read firmware file.', 13, 10, '$'
msg_fl_timeout: db 13, 10, 'Error: LPT handshake timeout during flash.', 13, 10, '$'
msg_fl_verify:  db 13, 10, 'Error: Flash write/verify failed at page 0x$'
msg_fl_write:   db 13, 10, 'Error: Flash write failed. Keep the power on. Run FLASH again.', 13, 10, '$'
msg_fl_restart: db 13, 10, 'Pages checked. No valid restart reply.', 13, 10, '$'
msg_fl_done:    db 13, 10, 'Pages checked. Loader accepted the restart command.', 13, 10, '$'
