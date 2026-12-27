; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Ring-0 VxD entry points, DDB, VMM/VPICD/VTD wrappers, and I/O port stubs.
.386p
.model flat

include vmm_defs.inc

; C functions in vxd_main.c (compiled with wcc386 -3s -mf: undecorated names).
extern vxd_init:near
extern vxd_exit:near
extern vxd_io_dispatch:near
extern vxd_handle_api:near
extern vxd_switch_timer:near
extern vxd_dss_timer:near
extern vxd_mpu_timer:near
extern vxd_mpu_vm_exit:near
extern vxd_rtc_tick:near

; Public exports and helpers for C.
public SND2LPT_DDB
public vxd_get_vmm_version
public vxd_install_io_handler
public vxd_remove_io_handler
public vxd_enable_trapping
public vxd_disable_trapping
public vxd_set_timeout
public vxd_cancel_timeout
public vxd_get_profile_hex
public vxd_get_profile_dec
public vxd_get_profile_bool
public vxd_vpicd_virt_irq8
public vxd_vpicd_virt_irq9
public vxd_vpicd_request
public vxd_dos_vm
public vxd_time_ms
public vxd_vpicd_mask
public vxd_vpicd_unmask
public vxd_vpicd_unhook
public vxd_vtd_begin_min
public vxd_vtd_end_min
public vxd_inb
public vxd_outb
public vxd_pushf_cli
public vxd_popf
public vxd_heap_alloc
public vxd_heap_free

; Locked resident code and DDB segment (must be Object 1 for VXDLDR).
_LTEXT segment dword public use32 'LCODE'
assume cs:_LTEXT, ds:flat, es:flat, ss:flat

ifndef VXD_SDK_VER
VXD_SDK_VER             equ 0400h
endif

SND2LPT_DDB label dword
    dd 0                        ; +00 DDB_Next
    dw VXD_SDK_VER              ; +04 DDB_SDK_Version (0400h Win9x, 030Ah Win3.1)
    dw SND2LPT_DEVICE_ID        ; +06 DDB_Req_Device_Number
    db 1                        ; +08 DDB_Dev_Major_Version
    db 0                        ; +09 DDB_Dev_Minor_Version
    dw 0                        ; +0A DDB_Flags
    db 'SND2LPT '               ; +0C DDB_Name (8 bytes)
    dd UNDEFINED_INIT_ORDER     ; +14 DDB_Init_Order
    dd offset SND2LPT_Control   ; +18 DDB_Control_Proc
    dd offset SND2LPT_V86_API   ; +1C DDB_V86_API_Proc
    dd offset SND2LPT_PM_API    ; +20 DDB_PM_API_Proc
    dd 0                        ; +24 DDB_V86_API_CSIP
    dd 0                        ; +28 DDB_PM_API_CSIP
    dd 0                        ; +2C DDB_Reference_Data
    dd 0                        ; +30 DDB_Service_Table_Ptr
    dd 0                        ; +34 DDB_Service_Table_Size
    dd 0                        ; +38 DDB_Win32_Service_Table
    dd 50726576h                ; +3C DDB_Prev ('Prev' dword value)
    dd 50h                      ; +40 DDB_Size
    dd 52737631h                ; +44 DDB_Reserved1 ('Rsv1' dword value)
    dd 52737632h                ; +48 DDB_Reserved2 ('Rsv2' dword value)
    dd 52737633h                ; +4C DDB_Reserved3 ('Rsv3' dword value)

g_rtc_irq_desc label dword
    dw 8                        ; VID_IRQ_Number (CMOS RTC IRQ8)
    dw 0                        ; VID_Options
    dd offset vxd_rtc_isr_stub  ; VID_Hw_Int_Proc
    dd 0                        ; VID_Virt_Int_Proc
    dd 0                        ; VID_EOI_Proc
    dd 0                        ; VID_Mask_Change_Proc
    dd 0                        ; VID_IRET_Proc
    dd 500                      ; VID_IRET_Time_Out

g_rtc_irq_handle dd 0

g_mpu_irq_desc label dword
    dw 9, 2                      ; IRQ 9, VPICD_OPT_CAN_SHARE
    dd offset vxd_mpu_pass_irq
    dd 0, 0, 0, 0, 500, 0

vxd_mpu_pass_irq proc near
    stc                          ; Leave physical IRQ 9 to the hardware driver.
    ret
vxd_mpu_pass_irq endp

; System Control dispatcher (EAX = message, ESI = optional DIOCPARAMETERS).
SND2LPT_Control proc near
    cmp eax, SYS_CRITICAL_INIT
    je  ctrl_ok
    cmp eax, DEVICE_INIT
    je  ctrl_init
    cmp eax, INIT_COMPLETE
    je  ctrl_ok
    cmp eax, SYS_DYNAMIC_DEVICE_INIT
    je  ctrl_init
    cmp eax, SYSTEM_EXIT
    je  ctrl_exit
    cmp eax, SYS_DYNAMIC_DEVICE_EXIT
    je  ctrl_exit
    cmp eax, VM_TERMINATE
    je  ctrl_vm_exit
    cmp eax, DESTROY_VM
    je  ctrl_vm_exit
    cmp eax, W32_DEVICEIOCONTROL
    je  ctrl_ioctl
ctrl_ok:
    clc
    ret

ctrl_init:
    pushad
    call vxd_init
    popad
    clc
    ret

ctrl_vm_exit:
    pushad
    push ebx
    call vxd_mpu_vm_exit
    add esp, 4
    popad
    clc
    ret

ctrl_exit:
    pushad
    call vxd_exit
    popad
    clc
    ret

ctrl_ioctl:
    pushad
    test esi, esi
    jz  ioctl_ok
    mov eax, [esi + DIOC_CODE]
    cmp eax, 0                  ; DIOC_OPEN / DIOC_GETVERSION
    je  ioctl_ok
    cmp eax, -1                 ; DIOC_CLOSEHANDLE
    je  ioctl_ok
    test eax, 8000h
    jz  ioctl_bad
    and eax, 0FFh
    push dword ptr [esi + DIOC_RET]
    push dword ptr [esi + DIOC_OUTLEN]
    push dword ptr [esi + DIOC_OUTBUF]
    push dword ptr [esi + DIOC_INLEN]
    push dword ptr [esi + DIOC_INBUF]
    push eax
    call vxd_handle_api
    add esp, 24
    test eax, eax
    jnz ioctl_fail
ioctl_ok:
    popad
    xor eax, eax
    clc
    ret
ioctl_bad:
    popad
    mov eax, 50                 ; ERROR_NOT_SUPPORTED
    clc
    ret
ioctl_fail:
    mov [esp + 28], eax         ; overwrite saved EAX
    popad
    clc
    ret
SND2LPT_Control endp

; Shared PM / V86 API entry. ES:BX in Client_Reg_Struc points to snd2lpt_pm_req_t.
; EBX holds the VM handle required by every VMM_Map_Flat call.
SND2LPT_V86_API proc near
SND2LPT_PM_API:
    pushad
    mov eax, (CRS_ES shl 8) or CRS_EBX
    VxDCall VMM_Map_Flat
    cmp eax, -1
    je  api_err
    mov edi, eax                ; EDI = flat pointer to snd2lpt_pm_req_t
    cmp word ptr [edi], 5332h   ; SND2LPT_API_SIG ('S2')
    jne api_err

    ; Reserve 4 dwords: [esp+0]=in_flat, [esp+4]=out_flat, [esp+8]=orig_es, [esp+12]=orig_ebx.
    sub esp, 16
    mov dword ptr [esp + 0], 0
    mov dword ptr [esp + 4], 0
    movzx eax, word ptr [ebp + CRS_ES]
    mov [esp + 8], eax
    mov eax, [ebp + CRS_EBX]
    mov [esp + 12], eax

    ; Map input buffer (in_seg:in_off). EBX remains the VM handle.
    cmp word ptr [edi + 8], 0   ; in_len
    je  api_map_out
    mov ax, [edi + 6]           ; in_seg
    mov [ebp + CRS_ES], ax
    movzx eax, word ptr [edi + 4] ; in_off
    mov [ebp + CRS_EBX], eax
    mov eax, (CRS_ES shl 8) or CRS_EBX
    VxDCall VMM_Map_Flat
    cmp eax, -1
    je  api_restore_err
    mov [esp + 0], eax

api_map_out:
    ; Map output buffer (out_seg:out_off). EBX remains the VM handle.
    cmp word ptr [edi + 14], 0  ; out_len
    je  api_do_call
    mov ax, [edi + 12]          ; out_seg
    mov [ebp + CRS_ES], ax
    movzx eax, word ptr [edi + 10] ; out_off
    mov [ebp + CRS_EBX], eax
    mov eax, (CRS_ES shl 8) or CRS_EBX
    VxDCall VMM_Map_Flat
    cmp eax, -1
    je  api_restore_err
    mov [esp + 4], eax

api_do_call:
    ; Restore original client ES:EBX before invoking C handler.
    mov eax, [esp + 12]
    mov [ebp + CRS_EBX], eax
    mov eax, [esp + 8]
    mov [ebp + CRS_ES], ax

    mov word ptr [edi + 16], 0  ; bytes_ret = 0
    mov esi, [esp + 0]          ; in_flat
    mov ecx, [esp + 4]          ; out_flat
    add esp, 16

    sub esp, 4                  ; local u32 bytes_ret
    mov edx, esp
    movzx eax, word ptr [edi + 14] ; out_len
    push edx
    push eax
    push ecx                    ; out_flat
    movzx eax, word ptr [edi + 8]  ; in_len
    push eax
    push esi                    ; in_flat
    movzx eax, word ptr [edi + 2]  ; fn
    push eax
    call vxd_handle_api
    add esp, 24
    pop edx                     ; bytes_ret
    mov [edi + 16], dx
    mov [edi + 18], ax          ; status
    mov [ebp + CRS_EAX], ax
    test eax, eax
    jnz api_set_cf
    and dword ptr [ebp + CRS_EFLAGS], NOT 1
    popad
    ret

api_restore_err:
    mov eax, [esp + 12]
    mov [ebp + CRS_EBX], eax
    mov eax, [esp + 8]
    mov [ebp + CRS_ES], ax
    add esp, 16
api_err:
    mov word ptr [ebp + CRS_EAX], 2
api_set_cf:
    or  dword ptr [ebp + CRS_EFLAGS], 1
    popad
    ret
SND2LPT_V86_API endp

; VMM I/O trap callback (EDX=port, ECX=type, EAX=data).
vxd_io_trap_stub proc near
    test ecx, 40h               ; ignore string I/O here
    jnz io_done
    test ecx, 04h               ; bit 2 = OUTPUT
    jnz io_out

    ; IN: read 1, 2, or 4 bytes.
    push ebx
    push esi
    push edi
    mov esi, edx                ; port
    mov edi, ecx                ; IO type
    xor ebx, ebx                ; result accumulator

    push 0
    push 0
    push esi
    call vxd_io_dispatch
    add esp, 12
    movzx ebx, al

    test edi, 18h               ; word (0x08) or dword (0x10)?
    jz  io_in_done
    lea ecx, [esi + 1]
    push 0
    push 0
    push ecx
    call vxd_io_dispatch
    add esp, 12
    movzx eax, al
    shl eax, 8
    or  ebx, eax

    test edi, 10h               ; dword?
    jz  io_in_done
    lea ecx, [esi + 2]
    push 0
    push 0
    push ecx
    call vxd_io_dispatch
    add esp, 12
    movzx eax, al
    shl eax, 16
    or  ebx, eax

    lea ecx, [esi + 3]
    push 0
    push 0
    push ecx
    call vxd_io_dispatch
    add esp, 12
    movzx eax, al
    shl eax, 24
    or  ebx, eax

io_in_done:
    mov eax, ebx
    pop edi
    pop esi
    pop ebx
    ret

io_out:
    push ebx
    push esi
    push edi
    mov esi, edx                ; port
    mov edi, ecx                ; IO type
    mov ebx, eax                ; data

    movzx eax, bl
    push eax
    push 1
    push esi
    call vxd_io_dispatch
    add esp, 12

    test edi, 18h               ; word or dword?
    jz  io_out_done
    movzx eax, bh
    push eax
    push 1
    lea ecx, [esi + 1]
    push ecx
    call vxd_io_dispatch
    add esp, 12

    test edi, 10h               ; dword?
    jz  io_out_done
    shr ebx, 16
    movzx eax, bl
    push eax
    push 1
    lea ecx, [esi + 2]
    push ecx
    call vxd_io_dispatch
    add esp, 12

    movzx eax, bh
    push eax
    push 1
    lea ecx, [esi + 3]
    push ecx
    call vxd_io_dispatch
    add esp, 12

io_out_done:
    pop edi
    pop esi
    pop ebx
io_done:
    ret
vxd_io_trap_stub endp

; VMM timeout callbacks.
vxd_switch_timer_stub proc near
    pushad
    call vxd_switch_timer
    popad
    ret
vxd_switch_timer_stub endp

vxd_dss_timer_stub proc near
    pushad
    call vxd_dss_timer
    popad
    ret
vxd_dss_timer_stub endp

vxd_mpu_timer_stub proc near
    pushad
    call vxd_mpu_timer
    popad
    ret
vxd_mpu_timer_stub endp

; CMOS RTC IRQ8 hardware ISR.
vxd_rtc_isr_stub proc near
    pushad
    ; Read CMOS register 0x0C to clear the RTC interrupt latch.
    mov al, 0Ch
    out 70h, al
    in  al, 71h
    call vxd_rtc_tick
    mov eax, [g_rtc_irq_handle]
    test eax, eax
    jz  rtc_no_eoi
    VxDCall VPICD_Phys_EOI
rtc_no_eoi:
    popad
    clc
    ret
vxd_rtc_isr_stub endp

; ---------------- C-callable wrappers ----------------

vxd_get_vmm_version proc near
    push ebx
    VxDCall VMM_Get_VMM_Version
    movzx eax, ax
    pop ebx
    ret
vxd_get_vmm_version endp

vxd_install_io_handler proc near
    push esi
    mov edx, [esp + 8]          ; port
    mov esi, offset vxd_io_trap_stub
    VxDCall VMM_Install_IO_Handler
    jc  inst_fail
    mov eax, 1
    pop esi
    ret
inst_fail:
    xor eax, eax
    pop esi
    ret
vxd_install_io_handler endp

vxd_remove_io_handler proc near
    mov edx, [esp + 4]          ; port
    VxDCall VMM_Remove_IO_Handler
    ret
vxd_remove_io_handler endp

vxd_enable_trapping proc near
    mov edx, [esp + 4]          ; port
    VxDCall VMM_Enable_Global_Trapping
    ret
vxd_enable_trapping endp

vxd_disable_trapping proc near
    mov edx, [esp + 4]          ; port
    VxDCall VMM_Disable_Global_Trapping
    ret
vxd_disable_trapping endp

; Timer selection: 0 = switch, 1 = DSS, 2 = MPU.
vxd_set_timeout proc near
    push esi
    push edx
    mov eax, [esp + 12]         ; ms
    mov edx, [esp + 16]         ; which
    test edx, edx
    jz  to_sw
    mov esi, offset vxd_mpu_timer_stub
    cmp edx, 2
    je  to_go
    mov esi, offset vxd_dss_timer_stub
    jmp to_go
to_sw:
    mov esi, offset vxd_switch_timer_stub
to_go:
    VxDCall VMM_Set_Global_Time_Out
    mov eax, esi
    pop edx
    pop esi
    ret
vxd_set_timeout endp

vxd_cancel_timeout proc near
    push esi
    mov esi, [esp + 8]
    test esi, esi
    jz  ct_done
    VxDCall VMM_Cancel_Time_Out
ct_done:
    pop esi
    ret
vxd_cancel_timeout endp

; u32 vxd_get_profile_hex(const char *sect, const char *key, u32 defval)
vxd_get_profile_hex proc near
    push esi
    push edi
    mov eax, [esp + 20]         ; defval
    mov esi, [esp + 12]         ; sect
    mov edi, [esp + 16]         ; key
    VxDCall VMM_Get_Profile_Hex_Int
    pop edi
    pop esi
    ret
vxd_get_profile_hex endp

vxd_get_profile_dec proc near
    push esi
    push edi
    mov eax, [esp + 20]         ; defval
    mov esi, [esp + 12]         ; sect
    mov edi, [esp + 16]         ; key
    VxDCall VMM_Get_Profile_Decimal_Int
    pop edi
    pop esi
    ret
vxd_get_profile_dec endp

vxd_get_profile_bool proc near
    push esi
    push edi
    mov eax, [esp + 20]         ; defval
    mov esi, [esp + 12]         ; sect
    mov edi, [esp + 16]         ; key
    VxDCall VMM_Get_Profile_Boolean
    pop edi
    pop esi
    ret
vxd_get_profile_bool endp

; Only DOS VMs can receive emulated MPU interrupts.
vxd_dos_vm proc near
    push ebx
    VxDCall VMM_Get_Cur_VM_Handle
    VxDCall VMM_Test_Sys_VM_Handle
    mov eax, 0
    jz  mpu_system_vm
    mov eax, ebx
mpu_system_vm:
    pop ebx
    ret
vxd_dos_vm endp

vxd_time_ms proc near
    VxDCall VMM_Get_System_Time
    ret
vxd_time_ms endp

vxd_vpicd_virt_irq9 proc near
    push edi
    mov edi, offset g_mpu_irq_desc
    VxDCall VPICD_Virtualize_IRQ
    jnc mpu_have_irq
    xor eax, eax
mpu_have_irq:
    pop edi
    ret
vxd_vpicd_virt_irq9 endp

vxd_vpicd_request proc near
    push ebx
    mov eax, [esp + 8]
    mov ebx, [esp + 12]
    cmp dword ptr [esp + 16], 0
    je  mpu_clear
    VxDCall VPICD_Set_Int_Request
    jmp short mpu_return
mpu_clear:
    VxDCall VPICD_Clear_Int_Request
mpu_return:
    pop ebx
    ret
vxd_vpicd_request endp

vxd_vpicd_virt_irq8 proc near
    push edi
    mov edi, offset g_rtc_irq_desc
    VxDCall VPICD_Virtualize_IRQ
    jc  vq_fail
    mov [g_rtc_irq_handle], eax
    pop edi
    ret
vq_fail:
    xor eax, eax
    mov [g_rtc_irq_handle], eax
    pop edi
    ret
vxd_vpicd_virt_irq8 endp

vxd_vpicd_mask proc near
    mov eax, [esp + 4]
    test eax, eax
    jz  vm_done
    VxDCall VPICD_Physically_Mask
vm_done:
    ret
vxd_vpicd_mask endp

vxd_vpicd_unmask proc near
    mov eax, [esp + 4]
    test eax, eax
    jz  vu_done
    VxDCall VPICD_Physically_Unmask
vu_done:
    ret
vxd_vpicd_unmask endp

vxd_vpicd_unhook proc near
    mov eax, [esp + 4]
    test eax, eax
    jz  vh_done
    cmp eax, [g_rtc_irq_handle]
    jne vh_release
    mov dword ptr [g_rtc_irq_handle], 0
vh_release:
    VxDCall VPICD_Force_Default_Behavior
vh_done:
    ret
vxd_vpicd_unhook endp

vxd_vtd_begin_min proc near
    mov eax, [esp + 4]
    VxDCall VTD_Begin_Min_Int_Period
    ret
vxd_vtd_begin_min endp

vxd_vtd_end_min proc near
    mov eax, [esp + 4]
    VxDCall VTD_End_Min_Int_Period
    ret
vxd_vtd_end_min endp

vxd_inb proc near
    mov dx, word ptr [esp + 4]
    in  al, dx
    movzx eax, al
    ret
vxd_inb endp

vxd_outb proc near
    mov dx, word ptr [esp + 4]
    mov al, byte ptr [esp + 8]
    out dx, al
    ret
vxd_outb endp

vxd_pushf_cli proc near
    pushfd
    pop eax
    cli
    ret
vxd_pushf_cli endp

vxd_popf proc near
    push dword ptr [esp + 4]
    popfd
    ret
vxd_popf endp

vxd_heap_alloc proc near
    push 1                      ; HEAPZEROINIT (fixed Ring-0 heap)
    push dword ptr [esp + 8]    ; size
    VxDCall VMM_HeapAllocate
    add esp, 8
    ret
vxd_heap_alloc endp

vxd_heap_free proc near
    mov eax, [esp + 4]
    test eax, eax
    jz  hf_done
    push 0
    push eax
    VxDCall VMM_HeapFree
    add esp, 8
hf_done:
    ret
vxd_heap_free endp

_LTEXT ends
end
