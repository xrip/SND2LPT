; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; SND2LPT.COM - Universal DOS mode switcher and port-trapping TSR for SND2LPT
; Assemble from dos/:
;   nasm -f bin -Wall -Wno-reloc-abs-word -Werror -o SND2LPT.COM snd2lpt.asm
; Assemble from repo root:
;   nasm -f bin -I dos/ -Wall -Wno-reloc-abs-word -Werror -o dos/SND2LPT.COM dos/snd2lpt.asm
;
; Usage:
;   SND2LPT [LPT1|LPT2|LPT3|ADDRxxx] [SET] <DEVICE> [PORTxxx] [ENT] [NOTSR]
;   SND2LPT [LPT1|LPT2|LPT3|ADDRxxx] DIAG | PINS | FLASH <FILE.BIN>
;   SND2LPT STATUS | UNLOAD | LIST | HELP

        bits 16
        cpu 8086
        org 0x0100

        jmp main

; ---- Resident section (386+ only, stays in RAM when a synth TSR is active) ----
        cpu 386
%include "snd2lpt/resident.inc"
%include "snd2lpt/drv_opl2.inc"
%include "snd2lpt/drv_tnd.inc"
%include "snd2lpt/drv_cms.inc"
%include "snd2lpt/drv_midi.inc"
%include "snd2lpt/drv_sid.inc"
%include "snd2lpt/drv_ay.inc"

        align 16
resident_end:

; ---- Transient section (discarded on TSR stay, 8086-safe until 386 check) ----
        cpu 8086
%include "snd2lpt/main.inc"

        cpu 386
%include "snd2lpt/emm_qemm.inc"

        cpu 8086
%include "snd2lpt/diag.inc"
%include "snd2lpt/flash.inc"
%include "snd2lpt/cli.inc"
%include "snd2lpt/data.inc"
