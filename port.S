.syntax unified
.thumb
.section .vectors,"a"
.word _stack, reset
.word fault, HardFault_Handler
.rept 7
.word fault
.endr
#ifdef FREERTOS
.word vPortSVCHandler, fault, 0, xPortPendSVHandler, xPortSysTickHandler
#else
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
    ldmia r0!, {r4-r11, lr}
    msr psp, r0
    ldr r1, =_stack
    msr msp, r1             /* discard launch frame */

    ldr r1, =0xe000e010
    movs r2, #7
    str r2, [r1]            /* start SysTick only after PSP is valid */
    bx lr

.thumb_func
PendSV_Handler:
    cpsid i
    mrs r0, psp             /* hardware already stacked r0-r3,r12,lr,pc,xPSR */
    tst lr, #16
    it eq
    vstmdbeq r0!, {s16-s31}
    stmdb r0!, {r4-r11, lr}
    ldr r1, =current
    ldr r2, [r1]
    str r0, [r2]            /* sp is the first TCB field */
    push {r1, lr}
    bl schedule
    pop {r1, lr}
    ldr r2, [r1]
    ldr r0, [r2]
    ldmia r0!, {r4-r11, lr}
    tst lr, #16
    it eq
    vldmiaeq r0!, {s16-s31}
    msr psp, r0
    cpsie i
    bx lr

/* Exercise both hardware and software halves of the FP context. */
.thumb_func
.global fp_probe
fp_probe:
    push {r4,lr}
    vpush {s16-s17}
    mov r4, r0
    vmov s16, r0
    vmov s0, r0
    movs r0, #2
    bl delay
    vmov r1, s16
    cmp r1, r4
    bne fault
    vpop {s16-s17}
    pop {r4,pc}
#endif

.text
.thumb_func
HardFault_Handler:
    tst lr, #4
    ite eq
    mrseq r0, msp
    mrsne r0, psp
    b diagnose
