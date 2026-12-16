#include "kernel.h"

#define REG(a) (*(volatile uint32_t *)(a))
#define LED REG(0x40020c18)
#define UART REG(0x40004400)

void print(const char *s) {
    while (*s) {
        while (!(UART & 0x80)) {}
        REG(0x40004404) = *s++;
    }
}

_Noreturn void fault(void) {
    __asm volatile("cpsid i");
    LED = 1u << 14;
    print("FAIL\r\n");
    for (;;) {}
}

static void hex(uint32_t n) {
    char out[9];
    for (unsigned i = 8; i; n >>= 4)
        out[--i] = "0123456789ABCDEF"[n & 15];
    out[8] = 0;
    print(out);
}

_Noreturn void diagnose(uint32_t *frame) {
    print("HardFault CFSR=");
    hex(REG(0xe000ed28));
    print(" HFSR=");
    hex(REG(0xe000ed2c));
    if ((uint32_t)frame >= 0x20000000 && (uint32_t)frame <= 0x2001ffe0
        && !((uint32_t)frame & 3)) {
        print(" PC=");
        hex(frame[6]);
        print(" LR=");
        hex(frame[5]);
    }
    print("\r\n");
    fault();
}

#ifdef BENCH
extern void benchmark(void);
#else
extern void fp_probe(unsigned);
static Mutex resource;
static volatile unsigned stage, peer_started;
static uint32_t origin;

static Events events;
static Queue queue;
static Timer timer;
static Semaphore gate = {0, 1};

static void producer(void) {
    take(&gate);
    for (unsigned i = 0; i < 20; ++i) send(&queue, i);
    signal_events(&events, 1);
}

static void timed_worker(void) {
    delay(1);
    if (receive(&queue) != 0) fault();
    give(&gate);
    send(&queue, 42);
}

static void check_timed_ipc(void) {
    uint32_t value = 99;
    if (take_for(&gate, 0) || receive_for(&queue, &value, 0)) fault();
    /* A tick can arrive between reading the clock and entering the API. */
    uint32_t before = now();
    if (take_for(&gate, 2) || now() - before < 2) fault();
    before = now();
    if (receive_for(&queue, &value, 2) || value != 99 || now() - before < 2) fault();
    for (unsigned i = 0; i < 8; ++i)
        if (!send_for(&queue, i, 0)) fault();
    if (send_for(&queue, 9, 0)) fault();
    before = now();
    if (send_for(&queue, 9, 2) || now() - before < 2) fault();
    create(timed_worker, 2);
    if (!send_for(&queue, 8, 5) || !take_for(&gate, 5)) fault();
    for (unsigned i = 1; i <= 8; ++i)
        if (!receive_for(&queue, &value, 0) || value != i) fault();
    if (!receive_for(&queue, &value, 5) || value != 42) fault();
    delay(2);
    print("PASS timed IPC\r\n");
}

static void check_ipc(void) {
    check_timed_ipc();
    Semaphore slots = {0, 2};
    if (!give(&slots) || !give(&slots) || give(&slots)) fault();
    take(&slots);
    take(&slots);
    for (unsigned n = 0; n < 2; ++n) {
        Task *worker = create(producer, 2);
        suspend(worker);
        delay(2);
        resume(worker);
        delay(2);
        if (!give(&gate)) fault();
        for (unsigned i = 0; i < 20; ++i)
            if (receive(&queue) != i) fault();
        wait_any(&events, 1);
        delay(2);
    }
    arm_timer(&timer, &events, 2, 3, 3);
    wait_any(&events, 2);
    wait_any(&events, 2);
    cancel_timer(&timer);
    arm_timer(&timer, &events, 4, 6, 0);
    if (wait_any(&events, 6) != 4) fault();
    if (wait_any_for(&events, 1, 0)) fault();
    arm_timer(&timer, &events, 2, 2, 0);
    uint32_t before = now();
    if (wait_any_for(&events, 1, 5)) fault();
    uint32_t elapsed = now() - before;
    if (elapsed < 5 || elapsed > 6) fault();
    if (wait_any_for(&events, 2, 0) != 2) fault();
    arm_timer(&timer, &events, 1, 2, 0);
    if (wait_any_for(&events, 1, 5) != 1 || wait_any_for(&events, 1, 0)) fault();
    print("PASS timed events\r\n");
    print("PASS IPC, timers, task reuse\r\n");
}

static void high(void) {
#ifdef TEST_FAULT
    __asm volatile("udf #0");
#endif
    origin = now();
    delay(10);
    if (stage != 1) fault();
    stage = 2;
    lock(&resource);
    if (stage != 3) fault();
    stage = 4;
    unlock(&resource);
    delay(100);
    if (stage != 6) fault();
    fp_probe(123);
    check_ipc();
    print("PASS FP context\r\n");
    LED = 1u << 12;
#ifdef NO_PI
    print("PASS inversion control\r\n");
#else
    print("PASS preemption, inheritance, handoff, round robin\r\n");
#endif
    for (;;) delay(1000);
}

static void medium(void) {
    delay(20);
    if (stage != 4) {
        while (now() - origin < 50) {}
        delay(2);
    }
    if (stage != 4) fault();
    stage = 5;
    for (;;) delay(1000);
}

static void low(void) {
    lock(&resource);
    fp_probe(789);
    stage = 1;
    while (now() - origin < 30) {} /* no voluntary yield */
    if (stage != 2) fault();
#ifndef NO_PI
    if (now() - origin >= 50) fault();
#endif
    stage = 3;
    unlock(&resource);
#ifdef NO_PI
    delay(4);
#endif
    if (stage != 5) fault();
    peer_started = 1;
    while (stage == 5) {}
    for (;;) delay(1000);
}

static void peer(void) {
    fp_probe(456);
    while (!peer_started) {}
    stage = 6;
    for (;;) delay(1000);
}

#endif

void reset(void) {
    extern uint32_t _load, _data, _edata, _bss, _end;
    uint32_t *src = &_load;
    for (uint32_t *p = &_data; p < &_edata;) *p++ = *src++;
    for (uint32_t *p = &_bss; p < &_end;) *p++ = 0;
    REG(0xe000ed88) |= 0xfu << 20;
    __asm volatile("dsb; isb" ::: "memory");
    REG(0xe000ed08) = 0x08000000;
    REG(0x40023830) |= 9; /* GPIOA, GPIOD */
    REG(0x40023840) |= 1u << 17;
    (void)REG(0x40023840);
    REG(0x40020c00) |= (1u << 24) | (1u << 28);
    REG(0x40020000) |= 2u << 4; /* PA2 AF7 */
    REG(0x40020020) |= 7u << 8;
    REG(0x40004408) = 139; /* HSI 16 MHz, 115200 */
    REG(0x4000440c) = 0x2008;
    print("STM32F407VG scheduler\r\n");
#ifdef BENCH
    benchmark();
    fault();
#else
    create(high, 3);
    create(medium, 2);
    create(low, 1);
    create(peer, 1);
    start();
#endif
}
