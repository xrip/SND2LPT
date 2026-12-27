; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Verified Windows 3.1 / 95 / 98 VxD service ordinals (checked against IDA vxd.cmt).

SND2LPT_DEVICE_ID       equ 3E70h
UNDEFINED_INIT_ORDER    equ 80000000h

; System Control messages
SYS_CRITICAL_INIT       equ 0000h
DEVICE_INIT             equ 0001h
INIT_COMPLETE           equ 0002h
SYSTEM_EXIT             equ 0005h
VM_TERMINATE            equ 000Ah
DESTROY_VM              equ 000Ch
SYS_DYNAMIC_DEVICE_INIT equ 001Bh
SYS_DYNAMIC_DEVICE_EXIT equ 001Ch
W32_DEVICEIOCONTROL     equ 0023h

; VMM services (device 0x0001)
VMM_Get_VMM_Version         equ 00010000h
VMM_Get_Cur_VM_Handle       equ 00010001h
VMM_Test_Sys_VM_Handle      equ 00010004h
VMM_Map_Flat                equ 0001001Ch
VMM_Set_Global_Time_Out     equ 0001003Ch
VMM_Cancel_Time_Out         equ 0001003Eh
VMM_Get_System_Time         equ 0001003Fh
VMM_HeapAllocate            equ 0001004Fh
VMM_HeapFree                equ 00010051h
VMM_Install_IO_Handler      equ 00010096h
VMM_Enable_Global_Trapping  equ 00010097h
VMM_Disable_Global_Trapping equ 00010099h
VMM_Get_Profile_Decimal_Int equ 000100ABh
VMM_Get_Profile_Hex_Int     equ 000100AFh
VMM_Get_Profile_Boolean     equ 000100B1h
VMM_Remove_IO_Handler       equ 00010116h   ; Win95/98 only (vmm_ver >= 0x0400)

; VPICD services (device 0x0003)
VPICD_Virtualize_IRQ        equ 00030001h
VPICD_Set_Int_Request       equ 00030002h
VPICD_Clear_Int_Request     equ 00030003h
VPICD_Phys_EOI              equ 00030004h
VPICD_Physically_Mask       equ 00030008h
VPICD_Physically_Unmask     equ 00030009h
VPICD_Force_Default_Behavior equ 00030011h

; VTD services (device 0x0005)
VTD_Begin_Min_Int_Period    equ 00050003h
VTD_End_Min_Int_Period      equ 00050004h

; Client_Reg_Struc offsets
CRS_EBX     equ 10h
CRS_EAX     equ 1Ch
CRS_EFLAGS  equ 2Ch
CRS_ES      equ 38h

; DIOCPARAMETERS offsets
DIOC_CODE   equ 0Ch
DIOC_INBUF  equ 10h
DIOC_INLEN  equ 14h
DIOC_OUTBUF equ 18h
DIOC_OUTLEN equ 1Ch
DIOC_RET    equ 20h

VxDCall macro svc
    db 0CDh, 20h
    dd svc
endm
