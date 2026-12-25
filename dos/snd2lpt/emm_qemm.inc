; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; EMM386 4.46+ and QEMM 7.03+ I/O virtualization install and unload (386+ only)

; Unload resident instance at [res_seg]:[res_cfg_off]. CF=1 returns an error message in DS:DX.
unload_resident:
        ; Check both chains before removing any traps.
        mov ax, 0x352D
        int 0x21
        mov ax, es
        cmp ax, [res_seg]
        jne .fail
        cmp bx, amis_handler
        jne .fail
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
