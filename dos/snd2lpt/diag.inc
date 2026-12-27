; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Transient only. Bit order is D0..D7, STROBE, AUTOFEED, INIT, SELIN.

ACK_BIT  equ 0x40
BUSY_BIT equ 0x80
PE_BIT   equ 0x20
ALL_PATHS equ ACK_BIT | BUSY_BIT | PE_BIT

diagnose:
        mov dx, diag_title
        call puts
        mov ax, [cfg_lpt_port]
        call put_hex16
        mov dx, msg_dot_crlf
        call puts
        mov byte [cfg_dev_id], 4
        mov ax, [res_seg]
        test ax, ax
        jz .start
        mov es, ax
        mov bx, [res_cfg_off]
        mov ax, [cfg_lpt_port]
        cmp ax, [es:bx+CFG_LPT_PORT]
        jne .start
        mov al, [es:bx+CFG_DEV_ID]
        mov [cfg_dev_id], al
.start:
        xor ax, ax
        call drive_levels
        call delay_2ticks
        cmp byte [req_mode], REQ_PINS
        jne .echo
        call probe_pins
        jmp diag_exit
.echo:
        mov al, 0xFF
        call send_pcvx_byte
        xor ax, ax
        call echo_frame
        cmp ax, 0xFFFF
        jne .scan
        ; If no data wire reaches the MCU, try clocking on the four controls.
        mov byte [paths], ALL_PATHS
        mov byte [clock_mask], 0x0F
        xor ax, ax
        call echo_frame
        cmp ax, 0xFFFF
        jne .scan
        call echo_end
        mov byte [failed], 1
        mov dx, diag_silent
        call puts
        mov dx, diag_advice
        call puts
        jmp diag_exit
.scan:
        ; Compare each response with its baseline so a stuck input does not
        ; make the other eleven wires appear faulty.
        mov [all_low], ax
        mov dx, diag_high
        call report_baseline
        mov ax, 0x0FFF
        call echo_frame
        cmp ax, 0xFFFF
        jne .baseline
        call echo_end
        mov byte [failed], 1
        mov dx, diag_incomplete
        call puts
        jmp diag_exit
.baseline:
        mov [all_high], ax
        xor ax, 0x0FFF
        mov dx, diag_low
        call report_baseline
        mov dx, diag_head
        call puts
        mov si, pin_names
        mov bx, 1
.next:
        mov dx, si
        call puts
        mov ax, bx
        call echo_frame
        mov di, ax
        xor di, [all_low]
        mov ax, bx
        xor ax, 0x0FFF
        call echo_frame
        xor ax, [all_high]
        cmp di, bx
        jne .bad
        cmp ax, bx
        jne .bad
        mov dx, diag_pin_ok
        call puts
        jmp short .advance
.bad:
        push ax
        mov byte [failed], 1
        mov dx, diag_mismatch
        call puts
        mov ax, di
        call show_bits
        mov dx, diag_sep
        call puts
        pop ax
        call show_bits
.advance:
        add si, PIN_LEN
        shl bx, 1
        cmp bx, 0x1000
        jb .next
        call echo_end
        mov dx, diag_eol
        call puts
        mov bl, [paths]
        call print_paths
        mov dx, diag_pass
        cmp byte [ack_only], 0
        je .checked
        mov dx, diag_pass_ack
.checked:
        cmp byte [failed], 0
        je .result
        mov dx, diag_error
.result:
        call puts

diag_exit:
        cmp byte [failed], 0
        jne .done
        mov ax, [cfg_lpt_port]
        call lpt_probe_
        mov cl, [cfg_dev_id]
        mov dx, 1
        shl dx, cl
        test ax, dx
        jz .done
        call send_pcvx_mode
.done:
        mov al, [failed]
        mov ah, 0x4C
        int 0x21

report_baseline:
        test ax, ax
        jz .done
        mov byte [failed], 1
        push ax
        call puts
        pop ax
        call show_bits
        mov dx, diag_eol
        call puts
.done:
        ret

; Control bits 0, 1 and 3 have inverted physical levels.
drive_levels:
        mov dx, [cfg_lpt_port]
        out dx, al
        add dx, 2
        mov al, ah
        xor al, CONTROL_CLEAR
        out dx, al
        ret

echo_end:
        xor ax, ax
        call drive_levels
        mov bx, 7
.wait:
        call delay_2ticks
        dec bx
        jnz .wait
        ret

; Toggle an entire port to clock the latched sample, least significant bit first.
; The repeated INs give the PY32 time to sample after the parallel transition.
; AX = stimulus on entry, sampled levels or FFFF on return.
echo_frame:
        push bx
        push di
        push ax
        call drive_levels
        call delay_2ticks
        pop ax
        mov bl, al
        mov dx, [cfg_lpt_port]
        cmp byte [clock_mask], 0xFF
        je .data
        mov bl, ah
        xor bl, CONTROL_CLEAR
        add dx, 2
.data:
        mov di, dx
        mov bh, 16
.bit:
        mov dx, di
        xor bl, [clock_mask]
        mov al, bl
        out dx, al
        mov dx, [cfg_lpt_port]
        inc dx
        mov cx, 32
.settle:
        in al, dx
        loop .settle
        xor al, 0x80
        shl al, 1
        rcr word [busy_word], 1
        shl al, 1
        rcr word [ack_word], 1
        shl al, 1
        rcr word [pe_word], 1
        dec bh
        jnz .bit

        mov di, 0xFFFF
        mov ax, [ack_word]
        mov bh, ACK_BIT
        mov dx, 0xA000
        mov bl, ah
        and bl, 0xF0
        cmp bl, 0xC0
        jne .ack
        mov dx, 0xC000
        mov byte [ack_only], 1
.ack:
        xor bl, bl
        call accept_word
        cmp byte [ack_only], 0
        jne .received
        mov ax, [busy_word]
        mov bh, BUSY_BIT
        mov dx, 0x3000
        call accept_word
        mov ax, [pe_word]
        mov bh, PE_BIT
        mov dx, ax
        and dx, 0xF000
        cmp dx, 0x5000
        je .pe
        mov dx, 0x3000
.pe:
        call accept_word
.received:
        and [paths], bl
        mov ax, di
        pop di
        pop bx
        ret

accept_word:
        xor ax, dx
        test ax, 0xF000
        jz .expected
        ; The two return tags differ by 9. Keep a crossed ACK as a fallback.
        xor ax, 0x9000
        test ax, 0xF000
        jnz .done
        or [crossed], bh
        cmp bh, ACK_BIT
        jne .done
        mov di, ax
        ret
.expected:
        test bl, bl
        jnz .compare
        mov di, ax
.compare:
        cmp ax, di
        jne .done
        or bl, bh
.done:
        ret

; Print the names of every input that responded to this stimulus.
show_bits:
        cmp ax, 0x0FFF
        ja .lost
        test ax, ax
        jz .none
        push si
        mov si, pin_names
.loop:
        shr ax, 1
        jnc .skip
        push ax
        mov dl, ' '
        mov ah, 2
        int 0x21
        mov dl, [si+2]
        int 0x21
        mov dl, [si+3]
        int 0x21
        pop ax
.skip:
        add si, PIN_LEN
        test ax, ax
        jnz .loop
        pop si
        ret
.lost:
        mov dx, diag_lost
        jmp puts
.none:
        mov dx, diag_none
        jmp puts

; BL contains the status bits that passed.
print_paths:
        mov bh, [crossed]
        mov si, path_names
        mov cx, 3
        cmp byte [ack_only], 0
        je .next
        mov cx, 1
.next:
        mov dx, [si+1]
        call puts
        mov dx, diag_ok
        test bl, [si]
        jnz .print
        mov byte [failed], 1
        mov dx, diag_fail
        test bh, [si]
        jz .print
        mov dx, diag_wrong
.print:
        call puts
        add si, 3
        loop .next
        ret



probe_pins:
        mov dx, diag_manual
        call puts
        mov si, pin_names
        mov bx, 1
.next:
        xor ax, ax
        call drive_levels
        mov dx, si
        call puts
        mov ax, bx
        call drive_levels
        xor ah, ah
        int 0x16
        cmp al, 27
        je .done
        add si, PIN_LEN
        shl bx, 1
        cmp bx, 0x1000
        jb .next
.done:
        xor ax, ax
        call drive_levels
        call delay_2ticks
        mov dx, diag_eol
        jmp puts

all_high   dw 0
all_low    dw 0
clock_mask db 0xFF
ack_only   db 0
paths      db ALL_PATHS
crossed    db 0
failed     db 0
ack_word   dw 0
busy_word  dw 0
pe_word    dw 0

pin_names:
        db 13,10,'02 D0    PA0  U1.19 $'
PIN_LEN equ $ - pin_names
        db 13,10,'03 D1    PA1  U1.20 $'
        db 13,10,'04 D2    PA2  U1.01 $'
        db 13,10,'05 D3    PA3  U1.02 $'
        db 13,10,'06 D4    PA4  U1.03 $'
        db 13,10,'07 D5    PA5  U1.04 $'
        db 13,10,'08 D6    PA6  U1.05 $'
        db 13,10,'09 D7    PA7  U1.06 $'
        db 13,10,'01 STRB  PF0  U1.16 $'
        db 13,10,'14 AUTO  PF1  U1.17 $'
        db 13,10,'16 INIT  PA12 U1.08 $'
        db 13,10,'17 SELIN PB7  U1.14 $'
%if ($ - pin_names) != 12 * PIN_LEN
    %error "Pin label width mismatch"
%endif

path_names:
        db ACK_BIT
        dw diag_ack
        db BUSY_BIT
        dw diag_busy
        db PE_BIT
        dw diag_pe
diag_title  db 'SND2LPT link test, LPT 0x$'
diag_high   db 'HIGH with all outputs LOW. Check DB25:$'
diag_low    db 'LOW with all outputs HIGH. Check DB25:$'
diag_head   db 'GPIO and U1 labels apply to PY32 only.',13,10
            db 'DB25     GPIO U1    Result or changed DB25 inputs HIGH / LOW$'
diag_ack    db '10 ACK   PA13 U1.10 $'
diag_busy   db '11 BUSY  PA14 U1.11 $'
diag_pe     db '12 PE    PA14 U1.11 $'
diag_pin_ok db 'OK$'
diag_ok     db 'OK',13,10,'$'
diag_wrong  db 'FAIL (wrong source, check PA13 vs PA14)',13,10,'$'
diag_fail   db 'FAIL (missing or inconsistent)',13,10,'$'
diag_mismatch db 'FAIL ->$'
diag_error  db 'FAIL: Check the marked DB25 pins. HIGH / LOW shows the observed inputs.',13,10,'$'
diag_incomplete db 'FAIL: Lost echo during the all-high check. Retry DIAG.',13,10,'$'
diag_lost   db ' no frame$'
diag_none   db ' none$'
diag_sep    db ' /$'
diag_eol    db 13,10,'$'
diag_pass   db 'PASS: 12 inputs and 3 status connections responded.',13,10,'$'
diag_pass_ack db 'PASS: 12 inputs and ACK responded (CH32).',13,10,'$'
diag_silent db 'No valid response. Cannot locate the fault without a return path.',13,10,'$'

diag_advice db 'PY32 only: retry after manual entry with the board running.',13,10
            db 'Link J4 pins 6 and 3 for 2 s. Disconnect the link. Run DIAG within 10 s.',13,10
            db 'Check LPT address, 5 V, GND, BOOT0 and UART removal. Try SND2LPT PINS.',13,10,'$'
diag_manual db 'Check the HIGH pin. GPIO labels are for PY32. Use DB25 numbers for CH32.',13,10
            db 'Any key: next. Esc: stop.$'
