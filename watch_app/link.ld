ENTRY(_start)
SECTIONS {
    . = 0;
    .text : { *(.text*) *(.rodata*) }
    /DISCARD/ : { *(.ARM.attributes) *(.comment) *(.note*) }
}
