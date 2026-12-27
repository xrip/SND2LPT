/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
.section .gm_bank, "a", %progbits
.balign 4
.global gm_bank_blob
gm_bank_blob:
.incbin GM_BANK_FILE
