; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; SND2LPT.COM. Run python dos/build.py from the repository root.

        bits 16
        cpu 8086
        segment _TEXT use16 public class=CODE align=16
        group DGROUP _TEXT _TAIL
        resb 0x100
..start:
        jmp main

        cpu 386
%include "snd2lpt/resident.inc"
%include "snd2lpt/drv_opl2.inc"
%include "snd2lpt/drv_tnd.inc"
%include "snd2lpt/drv_cms.inc"
%include "snd2lpt/drv_sid.inc"
%include "snd2lpt/drv_ay.inc"

; Other devices release the MPU-401 code and state when they stay resident.
resident_base_end:
%include "snd2lpt/drv_midi.inc"
        segment _TAIL use16 public class=CODE align=16
resident_end:

        cpu 8086
%include "snd2lpt/main.inc"

        cpu 386
%include "snd2lpt/emm_qemm.inc"

        cpu 8086
%include "snd2lpt/diag.inc"
%include "snd2lpt/flash.inc"
%include "snd2lpt/cli.inc"
%include "snd2lpt/data.inc"
