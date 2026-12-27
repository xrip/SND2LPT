/* SND2LPT. Only the converted data go into XIP flash. */
#ifdef _WIN32
.section .rdata$la, "dr"
#elif defined(LA_SRAM_BENCH)
.section .rodata.la_sram, "a", %progbits
#else
.section .la_bank, "a", %progbits
#endif
.balign 4
.global la_pcm
la_pcm:
#ifdef LA_SRAM_BENCH
/* PCM 77 uses the first 16384 words on both models. */
.incbin LA_BANK_FILE, 0, 32768
#else
.incbin LA_BANK_FILE, 0, 1048576
#endif
.global la_banks
la_banks:
.incbin LA_BANK_FILE, 1048576
.global la_bank_tag
la_bank_tag:
.ascii "LA32"
#ifdef __linux__
.section .note.GNU-stack, "", %progbits
#endif
