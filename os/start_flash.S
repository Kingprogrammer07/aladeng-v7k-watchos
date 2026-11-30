.section .text._start, "ax"
.arm
.global _start

_start:
    /* Ensure SVC mode, IRQ & FIQ disabled */
    mrs     r0, cpsr
    bic     r0, r0, #0x1F
    orr     r0, r0, #0xD3
    msr     cpsr_c, r0

    /* Set stack in internal SRAM */
    ldr     sp, =__stack_top__

    /* Copy .data from Flash LMA to SRAM VMA */
    ldr     r0, =__data_load__
    ldr     r1, =__data_start__
    ldr     r2, =__data_end__
1:
    cmp     r1, r2
    bge     2f
    ldr     r3, [r0], #4
    str     r3, [r1], #4
    b       1b

    /* Zero .bss */
2:
    ldr     r0, =__bss_start__
    ldr     r1, =__bss_end__
    mov     r2, #0
3:
    cmp     r0, r1
    bge     4f
    str     r2, [r0], #4
    b       3b

4:
    ldr     r0, =flash_main
    bx      r0
5:
    b       5b
