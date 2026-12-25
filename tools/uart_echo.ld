ENTRY(start)
MEMORY { RAM (rwx) : ORIGIN = 0x20000800, LENGTH = 3K }
SECTIONS {
 .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) *(.data*) } > RAM
 .bss : { *(.bss*) } > RAM
}
