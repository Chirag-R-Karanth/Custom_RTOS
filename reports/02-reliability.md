# Phase 2 | Failure detection and regression testing

[Implementation and review](https://github.com/Chirag-R-Karanth/Custom_RTOS/pull/2) · [CI workflow](../.github/workflows/qemu.yml)

## Objective and method

A successful demonstration alone gives little evidence that faults are detected. The regression suite boots separate firmware images with controlled faults. Each image has its own serial log. A diagnostic run succeeds only when the harness finds its expected signature. A timeout by itself cannot satisfy the test.

The scheduler checks the stack fill word and saved stack pointer on a switch. The HardFault handler selects MSP or PSP using EXC_RETURN, reads fault status registers and reports stacked PC and LR when the frame address passes the SRAM range and alignment checks.

## Results from the integrated build

| Image | UART evidence | Interpretation |
| --- | --- | --- |
| Normal | Three PASS lines and no FAIL | IPC, FP and scheduler checks completed |
| Canary injection | `STACK overflow`, then `FAIL` | Corruption detected during scheduling |
| Undefined instruction | `CFSR=00010000 HFSR=40000000 PC=0800071A LR=08000099` | Undefined instruction escalated to HardFault |
| MPU write added in phase 4 | `CFSR=00000082 HFSR=40000000 PC=08000410 LR=0800099B` | Data access violation with valid fault address flag |

Run `make -B check` to reproduce the cases. Decode an address using the matching ELF, for example `arm-none-eabi-addr2line -e build/fault.elf 0x0800071A`. Compiler and source changes can move instructions.

## Operational limits

Canaries detect damage after a write. The later MPU guard can stop a direct write into the protected range. Neither detects every invalid memory access. Fault reporting assumes a usable handler stack and functioning UART. The firmware halts after reporting a failure. It has no automatic recovery or persistent crash log.
