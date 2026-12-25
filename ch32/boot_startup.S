/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* Minimal RV32EC startup for CH32V003F4P6 System Boot Flash (0x1FFFF000). */

    .section .init, "ax", @progbits
    .align 2
    .global _boot_start
    .type _boot_start, @function
_boot_start:
    .option push
    .option norelax
    la      gp, __global_pointer$
    .option pop
    la      sp, _estack
    j       boot_main
