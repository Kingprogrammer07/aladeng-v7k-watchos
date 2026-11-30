ENTRY(_start)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x10020500, LENGTH = 4M
    SRAM  (rwx) : ORIGIN = 0x70008000, LENGTH = 12K
}

SECTIONS
{
    .text : {
        *(.text._start)
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > FLASH

    .data : {
        . = ALIGN(4);
        __data_start__ = .;
        *(.data*)
        . = ALIGN(4);
        __data_end__ = .;
    } > SRAM AT > FLASH

    __data_load__ = LOADADDR(.data);

    .bss (NOLOAD) : {
        . = ALIGN(4);
        __bss_start__ = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        __bss_end__ = .;
    } > SRAM

    __stack_top__ = ORIGIN(SRAM) + LENGTH(SRAM);
}
