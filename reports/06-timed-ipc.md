# Phase 6 · Timed semaphores and queues

Use these thread APIs when the producer or consumer may be delayed. Each returns 1 on success and 0 on timeout. A timeout of zero tries once without blocking.

| Call | Success | Timeout |
| --- | --- | --- |
| `take_for(&gate, ticks)` | Takes one token | Takes no token |
| `send_for(&queue, value, ticks)` | Appends one word | Adds nothing |
| `receive_for(&queue, &word, ticks)` | Removes the oldest word and writes it to `word` | Leaves `word` unchanged |

Supply a valid writable output pointer even when polling. The status is separate from the payload, so zero is a valid message. The original blocking APIs still wait indefinitely.

All timed IPC operations use the same deadline rule as [timed events](05-timed-events.md). After blocking, the caller must run before expiry to claim the resource. If another task gets there first, the caller retries with the original deadline.

Run `make check` and look for `PASS timed IPC` in `build/serial.log`. The demo checks polling, three two-tick timeouts, and FIFO order across a full queue. A lower-priority worker frees a slot, gives a token and sends the final word, exercising all three wakeups.
