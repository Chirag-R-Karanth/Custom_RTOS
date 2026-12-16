#include "kernel.h"

#define REG(addr) (*(volatile uint32_t *)(addr))
#define LIMIT 6
struct task {
    uint32_t *sp;
    unsigned base, priority;
    uint32_t wake;
    int sleeping, suspended, dead;
    void *blocked;
    Mutex *waiting, *held;
};

static Task tasks[LIMIT];
/* Each aligned 32-byte red zone is an MPU no-access region. */
static _Alignas(32) struct {
    uint32_t guard[8], words[256];
} storage[LIMIT];
#define STACK(i) storage[i].words
static unsigned count;
static volatile uint32_t ticks;
Task *volatile current;

static void enter(void) { __asm volatile("cpsid i" ::: "memory"); }
static void leave(void) { __asm volatile("cpsie i" ::: "memory"); }
static void dispatch(void) {
    REG(0xe000ed04) = 1u << 28;
    leave();
    __asm volatile("dsb; isb" ::: "memory");
}

static Timer *timers[4];

Task *create(void (*entry)(void), unsigned priority) {
    enter();
    unsigned i = 0;
    while (i < count && !tasks[i].dead) ++i;
    if (!entry || i == LIMIT || (current && !priority)) fault();
    if (i == count) ++count;
    Task *t = &tasks[i];
    for (unsigned j = 0; j < sizeof *t; ++j) ((unsigned char *)t)[j] = 0;
    for (unsigned j = 0; j < 256; ++j) STACK(i)[j] = 0xa5a5a5a5;
    uint32_t *frame = STACK(i) + 256 - 17;
    for (unsigned j = 0; j < 17; ++j) frame[j] = 0;
    frame[8] = 0xfffffffd;
    ++frame;
    frame[15] = 1u << 24;
    frame[14] = (uint32_t)entry & ~1u;
    frame[13] = (uint32_t)task_exit;
    t->sp = frame - 1;
    t->base = t->priority = priority;
    if (current) dispatch(); else leave();
    return t;
}

/* Scan from the successor so equal priorities rotate. */
void schedule(void) {
    if (current) {
        uint32_t *bottom = STACK(current - tasks);
#ifdef TEST_CANARY
        *bottom = 0;
#endif
        if (*bottom != 0xa5a5a5a5 || (uint32_t)current->sp < (uint32_t)(bottom + 1)
            || (uint32_t)current->sp > (uint32_t)(bottom + 239)) {
            print("STACK overflow\r\n");
            fault();
        }
    }
    unsigned i = current ? (unsigned)(current - tasks) + 1 : 0;
    Task *best = 0;
    for (unsigned n = 0; n < count; ++n) {
        if (i == count) i = 0;
        Task *t = &tasks[i++];
        if (!t->dead && !t->suspended && !t->blocked && !t->waiting && !t->sleeping && (!best || t->priority > best->priority))
            best = t;
    }
    if (!best) fault();
    current = best;
}

uint32_t now(void) { return ticks; }

static void wake_all(void *object) {
    for (unsigned i = 0; i < count; ++i)
        if (tasks[i].blocked == object) {
            tasks[i].blocked = 0;
            tasks[i].sleeping = 0;
        }
}

#ifdef TRACE
static void decimal(unsigned value) {
    char buf[12];
    char *p = buf + sizeof buf;
    *--p = 0;
    do { *--p = '0' + value % 10; } while ((value /= 10));
    print(p);
}

/* QEMU diagnostic build only. Never wait on UART in production SysTick. */
static void sample(void) {
    unsigned id = current - tasks;
    unsigned free = 0;
    while (free < 256 && STACK(id)[free] == 0xa5a5a5a5) ++free;
    print("@");
    decimal(ticks);
    print(",");
    decimal(id);
    print(",");
    decimal(1024 - 4 * free);
    print(",");
    decimal(current->priority);
    print("\r\n");
}
#endif

void tick(void) {
    ++ticks;
#ifdef TRACE
    if (ticks <= 60) sample();
#endif
    for (unsigned i = 0; i < 4; ++i) {
        Timer *t = timers[i];
        if (!t || t->due != ticks) continue;
        t->target->bits |= t->bits;
        wake_all(t->target);
        if (t->period) t->due += t->period;
        else timers[i] = 0;
    }
    for (unsigned i = 0; i < count; ++i)
        if (tasks[i].sleeping && tasks[i].wake == ticks) {
            tasks[i].sleeping = 0;
            tasks[i].blocked = 0;
        }
    REG(0xe000ed04) = 1u << 28;
}

void delay(uint32_t n) {
    enter();
    current->wake = ticks + n;
    current->sleeping = n != 0;
    dispatch();
}

/* One held mutex per task keeps priority donation single-level. */
void lock(Mutex *m) {
    enter();
    if (current->held) fault();
    if (!m->owner) {
        m->owner = current;
        current->held = m;
        leave();
        return;
    }
    current->waiting = m;
#ifndef NO_PI
    if (m->owner->priority < current->priority)
        m->owner->priority = current->priority;
#endif
    dispatch();
}

void unlock(Mutex *m) {
    enter();
    if (m->owner != current) fault();
    Task *next = 0;
    for (unsigned i = 0; i < count; ++i) {
        Task *t = &tasks[i];
        if (t->waiting == m && (!next || t->priority > next->priority))
            next = t;
    }
    current->held = 0;
    current->priority = current->base;
    m->owner = next;
    if (next) {
        next->waiting = 0;
        next->held = m;
    }
    dispatch();
}

static void idle(void) { for (;;) __asm volatile("wfi"); }

_Noreturn void start(void) {
    extern _Noreturn void launch(void);
    if (((REG(0xe000ed90) >> 8) & 255) < LIMIT) fault();
    for (unsigned i = 0; i < LIMIT; ++i) {
        REG(0xe000ed98) = i;
        REG(0xe000ed9c) = (uint32_t)storage[i].guard;
        REG(0xe000eda0) = (1u << 28) | (4u << 1) | 1;
    }
    REG(0xe000ed94) = 5; /* privileged default map */
    __asm volatile("dsb; isb" ::: "memory");
#ifdef TEST_MPU
    *(volatile uint32_t *)storage[0].guard = 1;
#endif
    create(idle, 0);
    schedule();
    REG(0xe000ed20) = 0x80ff0000; /* SysTick above PendSV */
    REG(0xe000e014) = 16000 - 1;
    REG(0xe000e018) = 0;
    launch();
}

void suspend(Task *t) {
    enter();
    if (!t || t->dead || t->held || t->waiting || !t->base) fault();
    t->suspended = 1;
    dispatch();
}

void resume(Task *t) {
    enter();
    if (!t || t->dead) fault();
    t->suspended = 0;
    dispatch();
}

_Noreturn void task_exit(void) {
    enter();
    if (current->held || !current->base) fault();
    current->dead = 1;
    dispatch();
    for (;;) {}
}

/* Recheck the condition after wakeup, under the same interrupt mask. */
/* A null timeout waits indefinitely. Reuse the start tick across retries. */
static int block(void *object, uint32_t start_tick, const uint32_t *timeout) {
    if (timeout) {
        if (!*timeout) return 0;
        current->wake = start_tick + *timeout;
        current->sleeping = 1;
    }
    current->blocked = object;
    dispatch();
    enter();
    return !timeout || ticks - start_tick < *timeout;
}

static int take_impl(Semaphore *s, const uint32_t *timeout) {
    enter();
    uint32_t start_tick = ticks;
    while (!s->count)
        if (!block(s, start_tick, timeout)) { leave(); return 0; }
    --s->count;
    leave();
    return 1;
}

void take(Semaphore *s) { take_impl(s, 0); }
int take_for(Semaphore *s, uint32_t timeout) {
    return take_impl(s, &timeout);
}

int give(Semaphore *s) {
    enter();
    if (s->count >= s->limit) {
        leave();
        return 0;
    }
    ++s->count;
    wake_all(s);
    dispatch();
    return 1;
}

static int send_impl(Queue *q, uint32_t value, const uint32_t *timeout) {
    enter();
    uint32_t start_tick = ticks;
    while (q->used == 8)
        if (!block(q, start_tick, timeout)) { leave(); return 0; }
    q->data[(q->head + q->used++) % 8] = value;
    wake_all(q);
    dispatch();
    return 1;
}

void send(Queue *q, uint32_t value) { send_impl(q, value, 0); }
int send_for(Queue *q, uint32_t value, uint32_t timeout) {
    return send_impl(q, value, &timeout);
}

static int receive_impl(Queue *q, uint32_t *out, const uint32_t *timeout) {
    enter();
    uint32_t start_tick = ticks;
    while (!q->used)
        if (!block(q, start_tick, timeout)) { leave(); return 0; }
    *out = q->data[q->head];
    q->head = (q->head + 1) % 8;
    --q->used;
    wake_all(q);
    dispatch();
    return 1;
}

int receive_for(Queue *q, uint32_t *out, uint32_t timeout) {
    return receive_impl(q, out, &timeout);
}

uint32_t receive(Queue *q) {
    uint32_t value;
    receive_impl(q, &value, 0);
    return value;
}

void signal_events(Events *e, uint32_t bits) {
    enter();
    e->bits |= bits;
    wake_all(e);
    dispatch();
}

static uint32_t wait_events(Events *e, uint32_t mask, const uint32_t *timeout) {
    enter();
    uint32_t start_tick = ticks;
    while (!(e->bits & mask)) {
        if (!block(e, start_tick, timeout)) {
            leave();
            return 0;
        }
    }
    uint32_t value = e->bits & mask;
    e->bits &= ~value;
    leave();
    return value;
}

uint32_t wait_any(Events *e, uint32_t mask) {
    return wait_events(e, mask, 0);
}

uint32_t wait_any_for(Events *e, uint32_t mask, uint32_t timeout) {
    return wait_events(e, mask, &timeout);
}

void arm_timer(Timer *timer, Events *e, uint32_t bits, uint32_t after, uint32_t period) {
    enter();
    unsigned slot = 4;
    for (unsigned i = 0; i < 4; ++i) {
        if (timers[i] == timer) { slot = i; break; }
        if (!timers[i]) slot = i;
    }
    if (!timer || !after || !bits || !e || slot == 4) fault();
    *timer = (Timer){e, bits, ticks + after, period};
    timers[slot] = timer;
    leave();
}

void cancel_timer(Timer *timer) {
    enter();
    for (unsigned i = 0; i < 4; ++i)
        if (timers[i] == timer) timers[i] = 0;
    leave();
}
