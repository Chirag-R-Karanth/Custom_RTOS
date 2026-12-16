# Phase 5 · Timed event waits

Use `wait_any_for(&events, mask, timeout)` when a task needs to recover from a missing signal. The timeout is in scheduler ticks. A zero timeout polls once. The original `wait_any` still waits indefinitely.

The caller consumes all matching bits and receives their bitmask. A zero result means no match. Once a task blocks, it must resume before the deadline to consume bits. At or after the deadline it returns zero and leaves pending bits available. Suspension does not pause the timeout.

The scheduler uses the task's existing wake tick and blocked object. An event wakes all waiters on that group. Each waiter checks its own mask again and keeps its original deadline if the signal was unrelated. Expiry clears both wait conditions. This uses no software timer slots.

## Reproduce in QEMU

Run `make check` and look for `PASS timed events` in `build/serial.log`. The demo polls an empty group, waits five ticks while an unrelated bit arrives at tick two, then retrieves that bit with a poll. A second timer supplies a matching bit before expiry. A final poll checks that the wait consumed it.
