/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* Linker script for CH32V003F4P6 1,920-byte System Boot Flash (0x1FFFF000 mapped at 0x0). */

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 1920
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 2K
}

_estack = ORIGIN(RAM) + 0x7E0;
PROVIDE(__global_pointer$ = ORIGIN(RAM) + 0x400);

ENTRY(_boot_start)

SECTIONS
{
    .init :
    {
        . = ALIGN(4);
        KEEP(*(.init))
        . = ALIGN(4);
    } > FLASH

    .text :
    {
        . = ALIGN(4);
        *(.text*)
        *(.rodata*)
        *(.srodata*)
        . = ALIGN(4);
    } > FLASH

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        *(.bss*)
        *(.sbss*)
        *(COMMON)
        . = ALIGN(4);
    } > RAM

    /DISCARD/ :
    {
        *(.eh_frame*)
        *(.comment*)
    }
}
