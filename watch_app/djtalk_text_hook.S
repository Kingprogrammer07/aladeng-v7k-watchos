/* Additive stock DJTalk hook: short recording -> native text editor.
 * Linked at an independently checked unused SDK-stub interval. All calls
 * remain PC-relative within the original app; no replacement app entry.
 */
.syntax unified
.arch armv5te
.arm
.section .text,"ax",%progbits
.global djtalk_open_text
.equ GetApp, 0x27626c
.equ TopWindow, 0x260c44
.equ NativeInputText, 0x276af4
.equ NewText, 0x26d3ac
.equ MessageCount, 0x268ef0
.equ SetReference, 0x26d264
.equ SetTimestamp, 0x26d210
.equ SetDirection, 0x26d254
.equ SetText, 0x26d574
.equ CommitMessage, 0x26e6a8
.equ OriginalCleanup, 0x26e820

djtalk_open_text:
    /* Reuse the existing recording completion's six-register stack frame. */
    sub sp, sp, #16
    mov r0, #0
    str r0, [sp]             /* native text type; hardware layout unverified */
    adr r0, text_result
    str r0, [sp, #4]
    str r4, [sp, #8]         /* current ChatWin, no heap allocation on cancel */
    adr r0, title
    mov r1, #4
    mov r2, #128
    adr r3, empty
    bl NativeInputText
    add sp, sp, #16
    b OriginalCleanup
title: .hword 77, 97, 116, 110, 0
empty: .hword 0
.balign 4

.global text_result
text_result:
    push {r4-r8, lr}
    mov r4, r0
    mov r5, r1
    mov r6, r2
    cmp r4, #0
    cmpne r5, #0
    beq discard
    cmp r6, #1
    blo discard
    cmp r6, #128
    bhi discard
    bl GetApp
    cmp r0, #0
    beq discard
    mov r8, r0
    ldr r0, [r0, #0x60]
    cmp r0, #0
    beq discard
    bl TopWindow
    cmp r0, #0
    beq discard
    ldr r0, [r0, #4]
    cmp r0, #0
    beq discard
    ldr r0, [r0, #12]
    cmp r0, r4
    bne discard              /* compare active controller before reading Chat */
    ldr r0, [r4, #0x30]
    cmp r0, #0
    beq discard
    ldr r0, [r4, #0x2c]
    cmp r0, #0
    bne discard              /* never overwrite another pending message */
    mov r0, #0
    bl NewText
    movs r7, r0
    beq discard
    str r7, [r4, #0x2c]
    ldr r0, [r4, #0x5c]
    str r0, [r7, #0x14]
    ldr r0, [r8, #0x438]
    str r0, [r7, #0x20]
    ldr r0, [r4, #0x80]
    cmp r0, #0
    movne r0, #1
    str r0, [r7, #0x24]
    ldr r0, [r4, #0x30]
    bl MessageCount
    mov r1, r0
    mov r0, r7
    bl SetReference
    mov r0, r7
    mov r1, #0
    bl SetTimestamp
    mov r0, r7
    mov r1, #0
    bl SetDirection
    mov r0, r7
    mov r1, r5
    mov r2, r6
    bl SetText
    mov r8, #0
    b CommitMessage         /* stock UI row, serializer and ACK handling */
discard:
    mov r0, #0
    pop {r4-r8, pc}
.balign 4
