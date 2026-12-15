# Phase 1 | Kernel and task communication

[Implementation and review](https://github.com/Chirag-R-Karanth/Custom_RTOS/pull/1) · [Reproduce the build](../README.md)

## Objective

Let independent tasks exchange data and wait for work without spinning. Keep memory use bounded on an STM32F407VG and preserve the existing mutex inheritance behavior.

## Design

The kernel allocates six 1 KiB stacks and six task records. Idle occupies one slot. A task can sleep, wait for an IPC object or be suspended. A signal clears the IPC wait but leaves any suspension in place. PendSV scans the records starting after the current task. It selects the highest effective priority and rotates equal priorities.

The queue stores eight 32-bit words in a circular buffer. Senders wait for space and receivers wait for data. Threads test the condition and register a wait while interrupts are masked. After a wakeup they recheck the condition because another thread may have consumed the resource first. A mutex instead transfers ownership directly to one waiter.

Timer expiry sets event bits during SysTick. A period of zero requests one expiry. Repeated sets of an unconsumed bit coalesce, so a counting semaphore is preferable when each occurrence matters.

## Evidence

Run `make test` and inspect `build/serial.log`. The QEMU run printed `PASS IPC, timers, task reuse` and `PASS preemption, inheritance, handoff, round robin`.

| Exercise | Observed result |
| --- | --- |
| Give twice to a capacity-two semaphore, then try a third give | The third give was rejected |
| Send values 0 through 19 through an eight-word queue twice | Both sequences arrived in order across index wraparound |
| Create, suspend and resume a producer, then let it return | The next producer used the available slot without exhausting capacity |
| Consume two periodic events, cancel, then await a different one-shot bit | Only the one-shot bit was observed in the final wait |

## Limits

The scan and broadcast wakeups scale with the number of tasks. The fixed limit keeps the work bounded. Handles become invalid when tasks exit. The demo exercises suspension and resumption but does not independently test every suspension and wakeup ordering. Nested mutexes and ISR calls into blocking APIs remain unsupported.
