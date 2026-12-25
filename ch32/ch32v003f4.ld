/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* Minimal linker script for CH32V003F4P6 (16 KB Flash, 2 KB SRAM). */

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 16K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 2K
}

_estack = ORIGIN(RAM) + LENGTH(RAM);
PROVIDE(__global_pointer$ = ORIGIN(RAM) + 0x400);

ENTRY(_vector_base)

SECTIONS
{
    .init :
    {
        . = ALIGN(4);
        KEEP(*(.vectors))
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
        _etext = .;
    } > FLASH

    _sidata = LOADADDR(.data);

    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.ramfunc*)
        *(.data*)
        *(.sdata*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT > FLASH

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss*)
        *(.sbss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > RAM

    /DISCARD/ :
    {
        *(.eh_frame*)
        *(.comment*)
    }
}
