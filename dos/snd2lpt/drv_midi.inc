; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Modes 7, 11 and 12 use the same MPU-401 controller as the Windows VxD.

        extern mpu401_io_
        global mpu401_send_

MPU_TICK equ 4
MPU_INIT equ 5
MPU_UART_OFF  equ 12
MPU_COUNT_OFF equ 13
mpu_state:      times 100 db 0
mpu_old70:      dd 0
mpu_old71:      dd 0
mpu_old0a:      dd 0
mpu_result:     db 0
mpu_signaled:   db 0
mpu_rtc:        db 0
mpu_rate:       db 0
mpu_master:     db 0
mpu_slave:      db 0

; Open Watcom passes the state in AX and the S2P word in DX.
mpu401_send_:
        push bx
        push dx
        mov bl, dh
        xor bl, 1
        mov al, dl
        mov dx, [cfg_lpt_port]
        out dx, al
        add dx, 2
        mov al, bl
        out dx, al
        in al, dx
        mov al, bl
        or al, 4
        out dx, al
        pop dx
        pop bx
        ret

; The port trap and IRQ8 share the controller and the S2P data latch.
; In UART mode the RTC is idle, so data writes and empty status reads skip C.
midi_dispatch:
        cmp byte [mpu_state + MPU_UART_OFF], 0
        je .slow
        test cl, 4
        jnz .uart_out
        test dx, dx
        jz .slow
        cmp byte [mpu_state + MPU_COUNT_OFF], 0
        jne .slow
        mov al, 0x80
        ret
.uart_out:
        test dx, dx
        jnz .slow
        push ax
        push dx
        mov dl, al
        xor dh, dh
        call mpu401_send_
        pop dx
        pop ax
        ret
.slow:
        pushf
        cli
        cld
        pushad
        movzx bx, al
        test cl, 4
        jz .read
        add dx, 2
        jmp short .access
.read:
        test dx, dx
        jnz .access
        mov byte [mpu_signaled], 0
.access:
        mov ax, mpu_state
        call mpu401_io_
        mov [mpu_result], al
        test ah, 1
        jnz .timer
        mov byte [mpu_signaled], 0
.timer:
        test ah, 3
        jz .stop
        call mpu_start
        jmp short .done
.stop:
        call mpu_stop
.done:
        popad
        test cl, 4
        jnz .return
        mov al, [mpu_result]
.return:
        popf
        ret

; Use the RTC only while the controller has work. Do not change a timer
; that another program uses for an alarm, an update or a periodic event.
mpu_start:
        cmp byte [mpu_rtc], 0
        jne .done
        mov al, 0x0B
        out 0x70, al
        in al, 0x71
        test al, 0x70
        jnz .done
        mov ah, al
        mov al, 0x0A
        out 0x70, al
        in al, 0x71
        mov [mpu_rate], al
        ; Some chipsets reset the CMOS index after a read.
        mov al, 0x0A
        out 0x70, al
        mov al, [mpu_rate]
        and al, 0x70
        or al, 6                ; 1024 Hz
        out 0x71, al
        mov al, 0x0C
        out 0x70, al
        in al, 0x71
        mov al, 0x0B
        out 0x70, al
        mov al, ah
        or al, 0x40
        out 0x71, al
        in al, 0x21
        mov [mpu_master], al
        and al, 0xFB
        out 0x21, al
        in al, 0xA1
        mov [mpu_slave], al
        and al, 0xFE
        out 0xA1, al
        mov byte [mpu_rtc], 1
.done:
        ret

mpu_stop:
        cmp byte [mpu_rtc], 0
        je .done
        mov al, 0x0B
        out 0x70, al
        in al, 0x71
        mov ah, al
        mov al, 0x0B
        out 0x70, al
        mov al, ah
        and al, 0xBF
        out 0x71, al
        mov al, 0x0A
        out 0x70, al
        mov al, [mpu_rate]
        out 0x71, al
        mov al, 0x0C
        out 0x70, al
        in al, 0x71
        in al, 0xA1
        mov ah, [mpu_slave]
        and ah, 1
        or al, ah
        out 0xA1, al
        in al, 0x21
        mov ah, [mpu_master]
        and ah, 4
        or al, ah
        out 0x21, al
        mov byte [mpu_rtc], 0
.done:
        ret

; Use a private stack for the sequencer. The interrupted game can have
; very little stack space. A software interrupt runs on the game stack.
mpu_stack:      times 256 db 0
mpu_stack_end:
mpu_game_sp:    dd 0
mpu_vector:     db 0

mpu_irq8:
        cmp byte [cs:mpu_rtc], 0
        jne .ours
        jmp far [cs:mpu_old70]
.ours:
        push ax
        mov [cs:mpu_game_sp], sp
        mov [cs:mpu_game_sp+2], ss
        mov ax, cs
        mov ss, ax
        mov sp, mpu_stack_end
        pushad
        push ds
        push es
        mov ds, ax
        cld
        mov al, 0x0C
        out 0x70, al
        in al, 0x71
        mov byte [mpu_vector], 0
        test al, 0x40
        jz .eoi
        mov ax, mpu_state
        mov dx, MPU_TICK
        mov bx, 1024
        call mpu401_io_
        test ah, 1
        jnz .request
        test ah, 2
        jnz .eoi
        call mpu_stop
        jmp short .eoi
.request:
        cmp byte [mpu_signaled], 0
        jne .eoi
        ; A game can install its IRQ 2 handler at INT 0Ah or AT IRQ 9 at INT 71h.
        xor ax, ax
        mov es, ax
        mov eax, [es:0x71*4]
        test eax, eax
        jz .irq2
        cmp eax, [mpu_old71]
        je .irq2
        mov byte [mpu_vector], 0x71
        jmp short .mark
.irq2:
        mov eax, [es:0x0A*4]
        test eax, eax
        jz .eoi
        cmp eax, [mpu_old0a]
        je .eoi
        mov byte [mpu_vector], 0x0A
.mark:
        mov byte [mpu_signaled], 1
.eoi:
        mov al, 0x20
        out 0xA0, al
        out 0x20, al
        pop es
        pop ds
        popad
        lss sp, [cs:mpu_game_sp]
        pop ax
        cmp byte [cs:mpu_vector], 0x71
        je .signal9
        cmp byte [cs:mpu_vector], 0x0A
        jne .done
        int 0x0A
.done:
        iret
.signal9:
        int 0x71
        iret
