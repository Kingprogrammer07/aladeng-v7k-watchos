/* Independent, read-only ZMAEE ABI probe. NOT a bare-metal firmware image.
 * No file/network/flash access. No third-party implementation is included.
 * Payload is position independent and needs no global/R9 storage.
 */
.syntax unified
.arch armv5te
.arm
.section .text,"ax",%progbits
.global _start
.type _start,%function
_start:
    b describe

describe:
    mov r2, #80
    str r2, [r0]
    mov r2, #0
    str r2, [r1]
    str r2, [r1, #4]
    adr r2, on_event
    str r2, [r1, #8]
    bx lr

.type on_event,%function
on_event:
    /* Host owns context bytes 0..71; our private words start at +72. */
    push {r4-r8, lr}
    mov r4, r0
    cmp r1, #0
    bne finish
    mov r0, #1
    str r0, [r4, #72]       /* stage 1: handler entered */
    mov r0, #0
    str r0, [r4, #76]       /* no root table yet */
    adr r5, _start
    ldr r5, [r5, #-8]      /* loader writes ROOT into APP header +0x180 */
    cmp r5, #0
    beq finish
    ldr r6, [r5]
    cmp r6, #0
    beq finish
    mov r0, r5
    blx r6                 /* ROOT[0]: GetShell */
    cmp r0, #0
    beq finish
    mov r5, r0
    str r5, [r4, #76]
    mov r0, #2
    str r0, [r4, #72]      /* stage 2: shell obtained */
    ldr r6, [r5]
    cmp r6, #0
    beq finish
    ldr r6, [r6, #0x24]
    cmp r6, #0
    beq finish
    mov r0, r5
    mov r1, #0             /* CloseApplet(false), verified at ROM 0x2541a8 */
    blx r6
finish:
    mov r0, #0             /* preserve observed stock handler return convention */
    pop {r4-r8, pc}
.size on_event, .-on_event
