; Synthetic MPU-401 client for SND2LPT.COM. Run after the MIDI TSR starts.
        bits 16
        cpu 386
        org 0x100

        mov dx, 0x331
        mov al, 0xFF
        call command
        mov al, 0xAC
        call command
        mov ah, 0x15
        call expect
        mov al, 0xAD
        call command
        mov ah, 1
        call expect
        mov al, 0xE0
        call command
        mov al, 120
        call data
        mov al, 0xAF
        call command
        mov ah, 120
        call expect
        mov byte [step], '2'
        mov al, 0xC4
        call command
        mov al, 0xEC
        call command
        mov al, 1
        call data
        mov al, 0xB8
        call command
        mov al, 8
        call command
        mov ah, 0xF0
        call expect
        mov byte [step], '3'
        xor al, al
        call data
        mov al, 0xC1
        call data
        xor al, al
        call data
        mov ah, 0xF0
        call expect
        mov al, 4
        call data
        mov al, 0x91
        call data
        mov al, 60
        call data
        mov al, 100
        call data
        mov ah, 0xF0
        call expect
        mov byte [step], '4'
        xor al, al
        call data
        mov al, 0xFC
        call data
        mov ah, 0xFC
        call expect
        mov byte [step], '5'
        mov ax, 0x3571
        int 0x21
        mov [old_irq], bx
        mov [old_irq+2], es
        mov dx, notify
        mov ax, 0x2571
        int 0x21
        mov dx, 0x331
        mov al, 0xE7
        call command
        mov al, 4
        call data
        mov al, 0x95
        call command
        xor bx, bx
        mov es, bx
        mov bx, [es:0x46C]
.wait_irq:
        cmp byte [seen], 0
        jne .restore
        mov cx, [es:0x46C]
        sub cx, bx
        cmp cx, 9
        jb .wait_irq
.restore:
        push ds
        lds dx, [old_irq]
        mov ax, 0x2571
        int 0x21
        pop ds
        cmp byte [seen], 0
        je fail
        mov dx, 0x331
        mov ah, 0xFD
        call expect
        mov byte [step], '6'
        mov al, 0x94
        call command
        mov al, 0x3F
        call command
        in al, dx
        and al, 0xC0
        cmp al, 0x80
        jne fail
        mov dx, ok_msg
        mov ah, 9
        int 0x21
        ret

notify:
        mov byte [cs:seen], 1
        iret

command:
        out dx, al
        mov ah, 0xFE
expect:
        xor bx, bx
        mov es, bx
        mov bx, [es:0x46C]
.wait:
        in al, dx
        test al, 0x80
        jz .ready
        mov cx, [es:0x46C]
        sub cx, bx
        cmp cx, 9
        jb .wait
        jmp fail
.ready:
        dec dx
        in al, dx
        inc dx
        cmp al, ah
        jne fail
        ret

data:
        dec dx
        out dx, al
        inc dx
        ret

fail:
        mov dx, fail_msg
        mov ah, 9
        int 0x21
        mov ax, 0x4C01
        int 0x21
seen:   db 0
old_irq: dd 0
ok_msg: db 'PASS MPU-401 commands, timed notes, IRQ 9 and UART',13,10,'$'
fail_msg: db 'FAIL MPU-401 step '
step:   db '1',13,10,'$'
