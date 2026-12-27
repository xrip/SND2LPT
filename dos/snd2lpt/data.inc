; Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
; Transient data: device table, CLI tokens, and user messages

dev_emm386:     db 'EMMXXXX0', 0
dev_qemm:       db 'EMMQXXX0', 0

tok_diag:       db 'DIAG', 0
tok_pins:       db 'PINS', 0
tok_flash:      db 'FLASH', 0
tok_set:        db 'SET', 0
tok_list:       db 'LIST', 0
tok_help:       db 'HELP', 0
tok_status:     db 'STATUS', 0
tok_unload:     db 'UNLOAD', 0
tok_notsr:      db 'NOTSR', 0
tok_ent:        db 'ENT', 0
tok_lpt1:       db 'LPT1', 0
tok_lpt2:       db 'LPT2', 0
tok_lpt3:       db 'LPT3', 0
tok_buf:        times 16 db 0

DEV_ID          equ 2
DEV_PORTS       equ 3
DEV_BASE        equ 4
DEV_DISP        equ 6
DEV_LABEL       equ 8
DEV_STRIDE      equ 10

%macro DEV_ROW 6
        dw %1
        db %2, %3
        dw %4, %5, %6
%endmacro

dev_table:
        DEV_ROW dn_covox,  0,  0, 0,      0,             lbl_covox
        DEV_ROW dn_stereo, 1,  0, 0,      0,             lbl_stereo
        DEV_ROW dn_ftl,    2,  0, 0,      0,             lbl_ftl
        DEV_ROW dn_dss,    3,  0, 0,      0,             lbl_dss
        DEV_ROW dn_opl2,   4,  2, 0x0388, opl_dispatch , lbl_opl2
        DEV_ROW dn_tnd,    5,  1, 0x00C0, tnd_dispatch,  lbl_tnd
        DEV_ROW dn_tandy,  5,  1, 0x00C0, tnd_dispatch,  lbl_tnd
        DEV_ROW dn_cms,    6, 16, 0x0220, cms_dispatch,  lbl_cms
        DEV_ROW dn_midi,   7,  2, 0x0330, midi_dispatch, lbl_midi
        DEV_ROW dn_s2p,    7,  2, 0x0330, midi_dispatch, lbl_midi
        DEV_ROW dn_sid,    8, 32, 0x0280, sid_dispatch,  lbl_sid
        DEV_ROW dn_ssi,    8, 32, 0x0280, sid_dispatch,  lbl_sid
        DEV_ROW dn_ay,     9, 16, 0x0220, ay_dispatch,   lbl_ay
        DEV_ROW dn_csm,    9, 16, 0x0220, ay_dispatch,   lbl_ay
        DEV_ROW dn_sm,     9, 16, 0x0220, ay_dispatch,   lbl_ay
        DEV_ROW dn_opl3,  10,  4, 0x0388, opl_dispatch,  lbl_opl3
        DEV_ROW dn_mt32,  11,  2, 0x0330, midi_dispatch, lbl_mt32
        DEV_ROW dn_cm32l, 12,  2, 0x0330, midi_dispatch, lbl_cm32l
        dw 0

dn_covox:       db 'COVOX', 0
dn_stereo:      db 'STEREO', 0
dn_ftl:         db 'FTL', 0
dn_dss:         db 'DSS', 0
dn_opl2:        db 'OPL2', 0
dn_opl3:        db 'OPL3', 0
dn_tnd:         db 'TND', 0
dn_tandy:       db 'TANDY', 0
dn_cms:         db 'CMS', 0
dn_midi:        db 'MIDI', 0
dn_mt32:        db 'MT32', 0
dn_cm32l:       db 'CM32L', 0
dn_s2p:         db 'S2P', 0
dn_sid:         db 'SID', 0
dn_ssi:         db 'SSI', 0
dn_ay:          db 'AY', 0
dn_csm:         db 'CSM', 0
dn_sm:          db 'SM', 0

lbl_covox:      db '0: Covox Speech Thing$'
lbl_stereo:     db '1: Stereo-On-1$'
lbl_ftl:        db '2: FTL Sound Adapter$'
lbl_dss:        db '3: Disney Sound Source$'
lbl_opl2:       db '4: OPL2LPT (YM3812)$'
lbl_tnd:        db '5: TNDLPT (NCR 8496)$'
lbl_cms:        db '6: CMSLPT (2x SAA1099)$'
lbl_midi:       db '7: DreamBlaster S2P (General MIDI)$'
lbl_sid:        db '8: Innovation SSI-2001 (MOS 6581 SID)$'
lbl_ay:         db '9: Covox Sound Master / Dual AY8930$'
lbl_opl3:       db '10: OPL3LPT (YMF262, RP2040)$'
lbl_mt32:       db '11: Roland MT-32 (RP2040 LA)$'
lbl_cm32l:      db '12: Roland CM-32L (RP2040 LA)$'

msg_request:         db 'Sent mode request: $'
msg_lpt:         db ' on LPT 0x$'
msg_dot_crlf:     db '.', 13, 10, '$'
msg_tsr_1:        db 'TSR active: $'
msg_tsr_2:        db ' at 0x$'
msg_tsr_ent:      db ' + 0x0200$'
msg_tsr_3:        db ' -> LPT 0x$'
msg_tsr_emm:      db ' (EMM386)', 13, 10, '$'
msg_tsr_qemm:     db ' (QEMM)', 13, 10, '$'
msg_prev_unloaded:db 'Unloaded previous SND2LPT TSR.', 13, 10, '$'
msg_unloaded:     db 'SND2LPT TSR unloaded.', 13, 10, '$'
msg_not_loaded:   db 'SND2LPT TSR is not loaded.', 13, 10, '$'
msg_free_fail:    db 'TSR detached. DOS could not free its memory. Restart DOS.', 13, 10, '$'
msg_unload_fail:  db 'Error: Could not unload SND2LPT TSR.', 13, 10, '$'
msg_no_lpt:       db 'Error: Selected LPT port not present.', 13, 10, '$'
msg_no386:        db '8086/286 CPU: mode request sent without TSR (TSR requires 386+).', 13, 10, '$'
msg_no_emm:       db 'TSR needs EMM386 4.46+, QEMM 7.03+ or JEMM with QPIEMU.', 13, 10
                  db 'Use NOTSR to select the mode only.', 13, 10, '$'
msg_no_amis:      db 'Error: No free AMIS multiplex ID.', 13, 10, '$'

msg_usage:      db 'SND2LPT 2.0 - DOS driver and LPT firmware updater for PY32, CH32 and RP2040', 13, 10
                db 'Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)', 13, 10
                db 'Usage: SND2LPT [LPT1|LPT2|LPT3|ADDRxxx] [SET] <DEVICE> [PORTxxx] [ENT] [NOTSR]', 13, 10
                db '       SND2LPT [LPT1|LPT2|LPT3|ADDRxxx] DIAG | PINS | FLASH <FILE.BIN>', 13, 10
                db '       SND2LPT STATUS | UNLOAD | LIST | HELP', 13, 10
                db 'Examples: SND2LPT OPL2             SND2LPT SID 280 ENT', 13, 10
                db '          SND2LPT MIDI NOTSR       SND2LPT LPT1 AY 220', 13, 10, '$'

msg_list:       db 'Supported SND2LPT devices:', 13, 10
                db '  COVOX       - Mode 0: Covox Speech Thing (direct LPT)', 13, 10
                db '  STEREO      - Mode 1: Stereo-On-1 (direct LPT)', 13, 10
                db '  FTL         - Mode 2: FTL Sound Adapter (direct LPT)', 13, 10
                db '  DSS         - Mode 3: Disney Sound Source (direct LPT)', 13, 10
                db '  OPL2        - Mode 4: AdLib / OPL2LPT (TSR 0x388-0x389)', 13, 10
                db '  TND (TANDY) - Mode 5: Tandy 3-Voice / TNDLPT (TSR 0x0C0)', 13, 10
                db '  CMS         - Mode 6: Game Blaster / CMSLPT (TSR 0x220-0x22F)', 13, 10
                db '  MIDI (S2P)  - Mode 7: GM MIDI / S2P (TSR 0x330-0x331)', 13, 10
                db '  SID (SSI)   - Mode 8: Innovation SSI-2001 (TSR 0x280-0x29F, +ENT 0x200)', 13, 10
                db '  AY (CSM/SM) - Mode 9: Covox Sound Master (TSR 0x220-0x22F)', 13, 10
                db '  OPL3        - Mode 10: OPL3LPT (RP2040, TSR 0x388-0x38B)', 13, 10
                db '  MT32, CM32L - Modes 11, 12: Roland (RP2040 LA, TSR 0x330-0x331)', 13, 10
                db '  Modes 7, 11 and 12 support MPU-401 UART and intelligent playback.', 13, 10, '$'
