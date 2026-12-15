# Phase 3 | Observing priority inversion

[Implementation and review](https://github.com/Chirag-R-Karanth/Custom_RTOS/pull/3) · [Trace collector](../dashboard.py) · [Dashboard](../dashboard.html)

## Experiment

Low holds a mutex. High wakes at tick 10 and blocks on that mutex. Medium wakes at tick 20. The question is which runnable task receives CPU time while High waits. Run `make traces` for the assertions or `make dashboard` for the interactive view at http://127.0.0.1:8070.

## Results

The test received ticks 1 through 60 in order for both builds. Every reported stack estimate was between 1 and 1024 bytes. Both firmware runs completed their self-checks.

| Configuration | Sample at tick 25 | Effect |
| --- | --- | --- |
| Inheritance enabled | Low, effective priority 3 | Low runs above Medium and can release the mutex around tick 30 |
| Inheritance disabled | Medium, priority 2 | Low remains at priority 1 and waits while Medium works until tick 50 |

```mermaid
sequenceDiagram
    participant L as Low
    participant M as Medium
    participant H as High
    L->>L: Acquire mutex
    H->>L: Request mutex at tick 10
    alt Inheritance on
        L->>L: Run at priority 3 past tick 20
        L->>H: Transfer ownership
    else Inheritance off
        M->>M: Run from tick 20 until tick 50
        L->>H: Transfer ownership after Medium sleeps
    end
```

## Reading the dashboard

SysTick sends tick number, task slot, observed stack usage and effective priority. A local Python server streams the records to the browser. CPU percentage is the task's share of observed ticks. The stack estimate counts bytes above the initial untouched fill pattern. An unsampled task has no stack estimate.

A task can wake and block between two samples. The diagram explains the code path, while the tick-25 observation is the automated evidence. UART writes inside the trace build affect timing. These samples cannot establish exact blocking latency. The trace generator and assertions were exercised in QEMU. The browser presentation was not manually inspected.
