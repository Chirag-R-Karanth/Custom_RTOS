.syntax unified
.thumb
.section .vectors,"a"
.word _stack, reset
.word fault, HardFault_Handler
.rept 7
.word fault
.endr
.word SVC_Handler, fault, 0, PendSV_Handler, tick

.text
.thumb_func
.global launch
launch:
    svc #0
    b .

.thumb_func
SVC_Handler:
    ldr r0, =current
    ldr r0, [r0]
    ldr r0, [r0]
    ldmia r0!, {r4-r11}
    msr psp, r0
    ldr r1, =_stack
    msr msp, r1             /* discard launch frame */
    ldr lr, =0xfffffffd     /* return to thread mode on PSP */
    ldr r1, =0xe000e010
    movs r2, #7
    str r2, [r1]            /* start SysTick only after PSP is valid */
    bx lr

.thumb_func
PendSV_Handler:
    cpsid i
    mrs r0, psp             /* hardware already stacked r0-r3,r12,lr,pc,xPSR */
    stmdb r0!, {r4-r11}
    ldr r1, =current
    ldr r2, [r1]
    str r0, [r2]            /* sp is the first TCB field */
    push {r1, lr}
    bl schedule
    pop {r1, lr}
    ldr r2, [r1]
    ldr r0, [r2]
    ldmia r0!, {r4-r11}
    msr psp, r0
    cpsie i
    bx lr

.thumb_func
HardFault_Handler:
    tst lr, #4
    ite eq
    mrseq r0, msp
    mrsne r0, psp
    b diagnose
