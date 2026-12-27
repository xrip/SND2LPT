; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Resident core: AMIS INT 2Dh hook, config block, EMM386/QEMM traps, LPT pulse

CONTROL_SEND    equ 0x0E
CONTROL_CLEAR   equ 0x0B

amis_header:
        db 'SND2LPT '           ; 8-byte vendor
        db 'DRIVER  '           ; 8-byte product
        db 0                    ; no description
        dw cfg_block            ; config block offset right after AMIS header

cfg_block:
cfg_lpt_idx:    db 0            ; 0..2 = LPT1..3, 0xFF = ADDRxxx
cfg_emm_type:   db 0            ; 1 = EMM386, 2 = QEMM
cfg_dev_id:     db 0            ; 4..12
cfg_port_cnt:   db 0            ; 1, 2, 4, 16, or 32
cfg_base_port:  dw 0
cfg_lpt_port:   dw 0x0378
cfg_emm_handle: dw 0
cfg_qpi_entry:  dd 0
cfg_ent_mode:   db 0            ; 1 = also trap 0x200 -> 0xA5 (SID ENT)
cfg_ent_handle: dw 0
cfg_dispatch:   dw 0
cfg_mpu:        db 0            ; The resident driver owns the INT 70h hook.

CFG_EMM_TYPE    equ cfg_emm_type   - cfg_block
CFG_DEV_ID      equ cfg_dev_id     - cfg_block
CFG_PORT_CNT    equ cfg_port_cnt   - cfg_block
CFG_BASE_PORT   equ cfg_base_port  - cfg_block
CFG_LPT_PORT    equ cfg_lpt_port   - cfg_block
CFG_EMM_HANDLE  equ cfg_emm_handle - cfg_block
CFG_QPI_ENTRY   equ cfg_qpi_entry  - cfg_block
CFG_ENT_MODE    equ cfg_ent_mode   - cfg_block
CFG_ENT_HANDLE  equ cfg_ent_handle - cfg_block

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
        mov cx, 0x0101          ; version 1.1
        mov dx, cs
        mov di, amis_header
        iret
amis_hook_table:
        mov dx, cs
        mov bx, amis_hooks
        cmp byte [cs:cfg_mpu], 0
        je .done
        mov bx, amis_midi_hooks
.done:
        iret

amis_midi_hooks:
        db 0x70
        dw mpu_irq8
amis_hooks:
        db 0x2D
        dw amis_handler

amis_iret:
        iret

amis_retf:
        retf

; EMM386 I/O dispatch table (max 32 ports, patched for cfg_base_port + 0..cnt-1)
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
        je emm386_ent_handler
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
        ; QEMM supplies the client's DS. Use our resident segment here only.
        push ds
        push cs
        pop ds
        jmp short dispatch_io
qemm_chain:
        jmp far [cs:qemm_next]

; EMM386 I/O trap callback (DX=port, CL bit 2: 1=OUT 0=IN, AL=data)
emm386_io_handler:
        ; EMM386 supplies a writable data selector. Its CS alias is read-only.
        push ds
dispatch_io:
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
