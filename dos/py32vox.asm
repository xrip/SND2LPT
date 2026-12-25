; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; PY32VOX.COM - Universal DOS mode switcher and port-trapping TSR for py32vox
; Assemble from dos/:
;   nasm -f bin -Wall -Wno-reloc-abs-word -Werror -o PY32VOX.COM py32vox.asm
; Assemble from repo root:
;   nasm -f bin -I dos/ -Wall -Wno-reloc-abs-word -Werror -o dos/PY32VOX.COM dos/py32vox.asm
;
; Usage:
;   PY32VOX [LPT1|LPT2|LPT3|ADDRxxx] [SET] <DEVICE> [PORTxxx] [ENT] [NOTSR]
;   PY32VOX [LPT1|LPT2|LPT3|ADDRxxx] DIAG | PINS | FLASH <FILE.BIN>
;   PY32VOX STATUS | UNLOAD | LIST | HELP

        bits 16
        cpu 8086
        org 0x0100

        jmp main

; ---- Resident section (386+ only, stays in RAM when a synth TSR is active) ----
        cpu 386
%include "py32vox/resident.inc"
%include "py32vox/drv_opl2.inc"
%include "py32vox/drv_tnd.inc"
%include "py32vox/drv_cms.inc"
%include "py32vox/drv_midi.inc"
%include "py32vox/drv_sid.inc"
%include "py32vox/drv_ay.inc"

        align 16
resident_end:

; ---- Transient section (discarded on TSR stay, 8086-safe until 386 check) ----
        cpu 8086
%include "py32vox/main.inc"

        cpu 386
%include "py32vox/emm_qemm.inc"

        cpu 8086
%include "py32vox/diag.inc"
%include "py32vox/flash.inc"
%include "py32vox/cli.inc"
%include "py32vox/data.inc"
