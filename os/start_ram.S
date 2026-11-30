    .arch armv5te
    .syntax unified
    .section .text._start, "ax", %progbits
    .code 32
    .global _start
_start:
    /* Save BROM return link & switch to clean SRAM stack */
    mov     r4, sp
    ldr     sp, =__stack_top__
    push    {r4, lr}

    /* Zero .bss */
    ldr     r0, =__bss_start__
    ldr     r1, =__bss_end__
    mov     r2, #0
1:
    cmp     r0, r1
    bhs     2f
    str     r2, [r0], #4
    b       1b
2:
    bl      ram_main

    pop     {r4, lr}
    mov     sp, r4
    bx      lr
