ENTRY(_start)

MEMORY
{
    SRAM (rwx) : ORIGIN = 0x70008000, LENGTH = 12K
}

SECTIONS
{
    .text : {
        *(.text._start)
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > SRAM

    .data : {
        *(.data*)
        . = ALIGN(4);
    } > SRAM

    .bss (NOLOAD) : {
        __bss_start__ = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        __bss_end__ = .;
    } > SRAM

    __stack_top__ = ORIGIN(SRAM) + LENGTH(SRAM);
}
