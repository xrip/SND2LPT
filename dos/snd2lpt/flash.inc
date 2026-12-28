; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Transient code. The Windows tray uses the same image reader and VOXF protocol.
        extern dos_flash_
        global voxf_delay_, voxf_progress_

do_flash:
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
        mov bx, ax
        push bx
        mov ax, 0x4202
        xor cx, cx
        xor dx, dx
        int 0x21
        jc .seek_error
        ; Open Watcom passes the size in DX:AX, handle in BX and LPT in CX.
        mov cx, [cfg_lpt_port]
        call dos_flash_
        pop bx
        push ax
        mov ah, 0x3E
        int 0x21
        pop si
        test si, si
        jnz .failed
        mov dx, msg_fl_done
        jmp exit_ok_msg
.failed:
        mov dx, msg_fl_error
        call puts
.next_char:
        lodsb
        test al, al
        jz .end_text
        mov dl, al
        mov ah, 0x02
        int 0x21
        jmp .next_char
.end_text:
        mov dx, msg_dot_crlf+1
        jmp exit_err_msg
.seek_error:
        pop bx
        mov ah, 0x3E
        int 0x21
        mov dx, msg_fl_open
        jmp exit_err_msg

voxf_delay_:
        push ax
        push cx
        call delay_2ticks
        pop cx
        pop ax
        ret

; AL = chip, DX = pages sent, BX = total pages.
voxf_progress_:
        test dx, dx
        jnz .dot
        mov dx, msg_fl_ch32
        cmp al, 0x33
        je .detected
        mov dx, msg_fl_py32
        cmp al, 0x32
        je .detected
        mov dx, msg_fl_rp2040
        cmp bx, 512
        jbe .detected
        mov dx, msg_fl_bank
.detected:
        call puts
        mov ax, [cfg_lpt_port]
        call put_hex16
        mov dx, msg_fl_prog
        jmp puts
.dot:
        mov dl, '.'
        mov ah, 0x02
        int 0x21
        ret

flash_path:     times 64 db 0
msg_fl_nofile:  db 'Use SND2LPT FLASH <FILE.BIN|FILE.UF2>.', 13, 10, '$'
msg_fl_open:    db 'Cannot open the firmware file.', 13, 10, '$'
msg_fl_error:   db 13, 10, 'Error: $'
msg_fl_ch32:    db 'Detected CH32V003 on LPT 0x$'
msg_fl_py32:    db 'Detected PY32F003 on LPT 0x$'
msg_fl_rp2040:  db 'Detected RP2040 (application only) on LPT 0x$'
msg_fl_bank:    db 13, 10, 'Detected RP2040 (application and bank) on LPT 0x$'
msg_fl_prog:    db '. Flashing$'
msg_fl_done:    db 13, 10, 'Pages checked. Loader accepted the restart command.', 13, 10, '$'
