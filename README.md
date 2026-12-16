# STM32F407VG • preemptive scheduler

A small bare-metal Cortex-M4 kernel in C and Thumb assembly. The same ELF runs on an STM32F4DISCOVERY and in QEMU using the Netduino Plus 2 model (STM32F405). The emulator exercises the CPU, exceptions and serial output. It cannot verify F407VG board wiring, LEDs or real-time performance.

## Engineering reports

| Phase | Report | Branch |
| --- | --- | --- |
| 1 | [Kernel and task communication](reports/01-kernel.md) | `phase-1-kernel` |
| 2 | [Failure detection and regression testing](reports/02-reliability.md) | `phase-2-reliability` |
| 3 | [Observing priority inversion](reports/03-visualizer.md) | `phase-3-visualizer` |
| 4 | [Cortex-M4F port and FreeRTOS comparison](reports/04-cortex-m4f.md) | `phase-4-cortex-m4f` |
| 5 | [Timed event waits](reports/05-timed-events.md) | `phase-5-timed-events` |
| 6 | [Timed semaphores and queues](reports/06-timed-ipc.md) | `phase-6-timed-ipc` |

## Run in QEMU

![Build and serial output flow](docs/run.svg)

From Linux or a WSL shell in the repository root, install the tools once and run the test.

```sh
sudo apt-get update
sudo apt-get install --no-install-recommends make gcc-arm-none-eabi qemu-system-arm
make test
```

On this Windows workspace, open PowerShell in the project folder and run `wsl -- make test` with the installed tools.

Look for `PASS preemption, inheritance, handoff, round robin` in `build/serial.log`. The firmware keeps running, so the test stops QEMU after two seconds. The signal 15 message is expected. A missing PASS or any FAIL makes the test fail. Use `make run` for live output and Ctrl+C to quit. The first serial port is discarded and the second carries USART2. Instruction counting makes the tick sequence reproducible.

## Run on STM32F4DISCOVERY (STM32F407VG)

![Connection diagram for ST-LINK and optional receive-only serial adapter](docs/board.svg)

The drawing shows connections schematically. Follow the printed pin names on the board.

1. Install OpenOCD with `sudo apt-get install openocd`. Use a Linux host with USB access or attach the ST-LINK USB device to WSL first.
2. Leave both CN3 jumpers fitted for the onboard target. Connect CN1 (ST-LINK Mini-B) to the PC with a data cable.
3. Optionally connect a 3.3 V USB-UART adapter's RX to PA2 and ground to GND. Leave TX and power disconnected. Open the adapter at 115200 baud, 8N1, no flow control.
4. Run `make flash` to overwrite the target application, verify it and reset. Press the black reset button to repeat the test. Green LD4 (PD12) indicates success and red LD5 (PD14) indicates failure. If neither lights, check the flash log and serial output.

## What the test proves

| Tick (approx.) | Expected behavior |
| --- | --- |
| 0 | High (3) and medium (2) sleep. Low (1) takes the mutex and spins. Its peer (1) shares CPU ticks. |
| 10 | SysTick wakes high during busy work. High blocks on the mutex and donates priority 3 to low. |
| 20 | Medium wakes. An early run here triggers FAIL. Low retains the CPU through inheritance. |
| 30 | Low hands ownership directly to high and returns to priority 1. High releases the mutex and sleeps. Medium runs before low resumes. |
| 31 onward | Low signals its peer and spins. The peer must get a time slice to complete the test. High wakes around tick 110 and checks the result. |

[port.S](port.S) starts the first task with SVC. Each task uses its own PSP stack. Exception entry saves r0–r3, r12, LR, PC and xPSR. PendSV saves r4–r11 and EXC_RETURN, conditionally saves s16–s31 for an extended FP frame, calls [schedule](kernel.c) on MSP and restores the selected context. SysTick uses the reset clock of 16 MHz for a nominal 1 ms tick on hardware.

## Kernel limits

- Up to five application tasks plus idle, each with a static 1 KiB stack. Use positive priorities. Tasks can be created at runtime. Returning or calling `task_exit()` deletes the caller. Discard its handle on exit because slots are reused.
- Highest ready priority wins. Equal priorities rotate at each scheduling decision. Delay zero yields. Mutex waiters of equal priority use creation order.
- Call delay, lock and unlock only from tasks with interrupts enabled. Zero-initialize mutexes. Nested locks and non-owner releases trigger fault. Avoid sleeping while holding a mutex.
- Cortex-M4F with softfp calling convention, stack canaries checked at switches, no external interrupt handlers. The linker uses 1 MiB flash and 128 KiB contiguous SRAM and leaves CCM unused.

### IPC and lifecycle

See [kernel.h](kernel.h) and [demo.c](demo.c). Zero-initialize queues (eight 32-bit words), event groups and timers. Initialize semaphores with an initial count and limit (one for binary). Sends block on full, receives and takes block on empty. Event waits consume matching bits. Four timer slots signal event bits after a positive tick delay, with period zero for one-shot operation. Keep objects alive until users finish and timers stop. Suspend and resume preserve sleep and IPC waits. Mutex owners and waiters cannot be suspended. Use APIs from threads only. Capacity violations during task or timer creation trap.

### Regression tests

Run `make check` with Python 3 for normal operation, both dashboard modes, MPU guard violation, injected stack canary corruption and an undefined instruction. See `build/fault.log` for fault status and stacked registers. Decode PC with `arm-none-eabi-addr2line -e build/fault.elf 0xADDRESS`. Canary detection happens after context save and cannot prevent corruption.

### Scheduler dashboard

Run `make dashboard` with Python 3 installed, then open http://127.0.0.1:8070. Choose inheritance on or off and run again. Each run streams the first 60 tick samples over localhost from a fresh QEMU process. High can run and block between samples. CPU shares use tick counts and stack estimates use a fill pattern. The trace builds print from SysTick and are for emulation only. The control build keeps medium busy until tick 50 and disables donation. Run `make traces` for automated checks of both modes.

### Cortex-M4F protection and timing

Each task stack has a separate aligned 32-byte MPU no-access region below it. All tasks remain privileged and share SRAM. This catches writes into the guard but cannot isolate tasks or catch jumps over it. The FP probe checks s16 across a blocking call with different values in competing tasks. The Cortex-M4F handles s0–s15 and FPSCR on extended exception frames.

#### Compare with FreeRTOS

1. Install Git and `picolibc-arm-none-eabi` in addition to the build tools. Run `make bench-test`. This clones FreeRTOS-Kernel V11.1.0 under build, verifies the pinned commit, builds both kernels and checks 1,000 handoffs per image in QEMU. For an ARM toolchain with Newlib already installed, use `make bench-test LIBC_FLAGS=`.
2. Connect the board and serial terminal as above. From the repository root run the commands below separately. Record the UART output before flashing the next image. Each command overwrites the board application.

```sh
openocd -f interface/stlink.cfg -f target/stm32f4x.cfg -c "program build/custom.elf verify reset exit"
openocd -f interface/stlink.cfg -f target/stm32f4x.cfg -c "program build/freertos.elf verify reset exit"
```

Both builds use two equal-priority tasks, 1 KiB task stacks, a 1 kHz tick, 16 MHz HSI and GCC -Os. The measurement spans the sender's timestamp before yielding through the receiver's timestamp after dispatch, including API overhead and any intervening interrupts. Min, integer mean and max are in DWT cycles. Divide by 16 for microseconds. Reset between trials and compare the same statistic across several runs. Use `make flash` to restore the demo.

QEMU verifies handoffs only. Hardware timing has not been measured. Image sizes from `arm-none-eabi-size` include different static reservations and only the linked benchmark paths.
