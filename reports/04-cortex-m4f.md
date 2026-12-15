# Phase 4 | Cortex-M4F port and FreeRTOS comparison

[Assembly context switch](../port.S) · [Benchmark workload](../benchmark.c) · [Board and flashing instructions](../README.md)

## Context preservation and memory protection

PendSV records each task's exception return value alongside r4–r11. An extended frame indicates that FP state is active. In that case the handler also saves and restores s16–s31. The Cortex-M4F exception mechanism handles the lower FP registers and FPSCR. Competing tasks placed distinct patterns in s16, blocked, and checked the value after resumption. QEMU printed `PASS FP context`. This probe checks one representative register.

Six 32-byte aligned MPU regions protect the low ends of the task stacks. A deliberately injected write produced a data access fault. The guard limits stack damage within its address range. All tasks still run privileged with shared RAM.

## Benchmark method

Run `make -B check bench-test` with the dependencies in the README. The reference is FreeRTOS-Kernel V11.1.0 at commit `dbf70559b27d39c1fdb68dfb9a32140b6a6777a0`. Both images use the same startup code, UART, Cortex-M4F compiler options, equal-priority sender and receiver, and 256-word task stacks. Each sender reads DWT CYCCNT immediately before publishing a sample and yielding. The receiver reads CYCCNT after dispatch. Interrupts remain enabled during the workload.

## Local results

QEMU 11.1.3 ran the Netduino Plus 2 STM32F405 model in WSL. The intended physical target is an STM32F407VG. Section sizes below are bytes from `arm-none-eabi-size` for the benchmark images.

| Image | Handoffs | Text | Data | BSS | Cycle counter |
| --- | ---: | ---: | ---: | ---: | --- |
| Custom RTOS | 1,000 | 1,939 | 0 | 6,632 | Unavailable |
| FreeRTOS | 1,000 | 3,160 | 4 | 8,432 | Unavailable |

Both images completed the workload. The custom image linked less code in this configuration. Different static stack and heap reservations affect BSS, and unused sections were removed. These figures describe the two linked applications. They do not establish a general memory or speed advantage.

## Physical test record

No ST-LINK was detected during this run. On the same board, capture the UART summary for each image after reset. Record the board revision, actual core clock, compiler version and trial number with the readings. Repeat each trial and retain the raw output.

| Firmware | Minimum cycles | Mean cycles | Maximum cycles |
| --- | --- | --- | --- |
| Custom RTOS | Unmeasured | Unmeasured | Unmeasured |
| FreeRTOS | Unmeasured | Unmeasured | Unmeasured |

At 16 MHz, divide cycles by 16 to obtain microseconds. This includes yield API overhead, dispatch and intervening interrupts. A direct comparison of physical handoff latency remains open.
