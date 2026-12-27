; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; EMM386 4.46+ and QEMM 7.03+ I/O virtualization install and unload (386+ only)

; Called before the TSR starts. The port trap cannot call DOS to install an ISR.
mpu_install:
        mov ax, mpu_state
        mov dx, MPU_INIT
        call mpu401_io_
        mov ax, 0x350A
        int 0x21
        mov [mpu_old0a], bx
        mov [mpu_old0a+2], es
        mov ax, 0x3571
        int 0x21
        mov [mpu_old71], bx
        mov [mpu_old71+2], es
        mov ax, 0x3570
        int 0x21
        mov [mpu_old70], bx
        mov [mpu_old70+2], es
        mov dx, mpu_irq8
        mov ax, 0x2570
        int 0x21
        push ds
        pop es
        ret

; Unload resident instance at [res_seg]:[res_cfg_off]. CF=1 returns an error message in DS:DX.
unload_resident:
        ; Check the interrupt chains before removing any traps.
        mov ax, 0x352D
        int 0x21
        mov ax, es
        cmp ax, [res_seg]
        jne .fail
        cmp bx, amis_handler
        jne .fail
        cmp byte [es:cfg_mpu], 0
        je .ports
        mov ax, 0x3570
        int 0x21
        mov ax, es
        cmp ax, [res_seg]
        jne .fail
        cmp bx, mpu_irq8
        jne .fail
.ports:
        mov es, [res_seg]
        mov bx, [res_cfg_off]
        cmp byte [es:bx + CFG_EMM_TYPE], 1
        je .un_emm386
        cmp byte [es:bx + CFG_EMM_TYPE], 2
        je .un_qemm
        jmp .fail

.un_emm386:
        cmp byte [es:bx + CFG_ENT_MODE], 0
        je .un_emm_main
        push bx
        mov si, [es:bx + CFG_ENT_HANDLE]
        mov ax, 0x4A15
        mov bx, 1
        stc
        int 0x2F
        pop bx
        jc .fail
        ; If the main removal fails, a retry must skip the released handle.
        mov byte [es:bx + CFG_ENT_MODE], 0
.un_emm_main:
        mov si, [es:bx + CFG_EMM_HANDLE]
        mov ax, 0x4A15
        mov bx, 1
        stc
        int 0x2F
        jc .fail
        jmp .un_unhook

.un_qemm:
        mov ax, 0x1A06
        call far [es:bx + CFG_QPI_ENTRY]
        mov ax, es
        cmp ax, [res_seg]
        jne .fail
        cmp di, qemm_handler
        jne .fail
        cmp byte [es:bx + CFG_ENT_MODE], 0
        je .q_clr_main
        mov dx, 0x0200
        mov ax, 0x1A0A
        call far [es:bx + CFG_QPI_ENTRY]
.q_clr_main:
        mov dx, [es:bx + CFG_BASE_PORT]
        xor cx, cx
        mov cl, [es:bx + CFG_PORT_CNT]
.q_clrlp:
        push cx
        mov ax, 0x1A0A
        call far [es:bx + CFG_QPI_ENTRY]
        inc dx
        pop cx
        loop .q_clrlp
        mov es, [res_seg]
        mov di, [es:qemm_next]
        mov ax, [es:qemm_next + 2]
        push es
        mov es, ax
        mov bx, [res_cfg_off]
        push ds
        mov ds, [res_seg]
        mov ax, 0x1A07
        call far [ds:bx + CFG_QPI_ENTRY]
        pop ds
        pop es

.un_unhook:
        mov es, [res_seg]
        cmp byte [es:cfg_mpu], 0
        je .remove_amis
        push ds
        mov ds, [res_seg]
        pushf
        cli
        call mpu_stop
        popf
        lds dx, [mpu_old70]
        mov ax, 0x2570
        int 0x21
        pop ds
.remove_amis:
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
        mov dx, msg_free_fail   ; Preserve CF. The hooks are already gone.
        push ds
        pop es
        ret
.fail:
        mov dx, msg_unload_fail
        push ds
        pop es
        stc
        ret

; Read CX bytes via DOS IOCTL from character device DS:DX into DS:SI (CF=1 on error)
ioctl_read_dev:
        mov ax, 0x3D00
        int 0x21
        jc .ret
        mov bx, ax
        mov dx, si
        mov ax, 0x4402
        int 0x21
        pushf
        mov ah, 0x3E
        int 0x21
        popf
.ret:
        ret

try_emm386:
        mov dx, dev_emm386
        mov si, emm_ver_buf
        mov byte [si], 2
        mov cx, 2
        call ioctl_read_dev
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
        mov di, [tsr_end]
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
        mov di, [tsr_end]
        mov ax, 0x4A15
        xor bx, bx
        stc
        int 0x2F
        jnc .ent_installed
        mov byte [cfg_ent_mode], 0
        jmp .ok
.ent_installed:
        mov [cfg_ent_handle], ax
.ok:
        clc
        ret
.fail:
        stc
        ret

try_qemm:
        mov dx, dev_qemm
        mov si, qpi_buf
        mov cx, 4
        call ioctl_read_dev
        jnc .have_qpi
        ; JEMM's QPIEMU exports QPI through INT 2Fh without an EMMQXXX0 device.
        xor di, di
        mov es, di
        mov ax, 0x1684
        mov bx, 0x4354
        int 0x2F
        test al, al
        jnz .fail
        mov [qpi_buf], di
        mov [qpi_buf + 2], es
.have_qpi:
        mov eax, [qpi_buf]
        test eax, eax
        jz .fail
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
