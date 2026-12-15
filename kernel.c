#include "kernel.h"

#define REG(addr) (*(volatile uint32_t *)(addr))
#define LIMIT 6
struct task {
    uint32_t *sp;
    unsigned base, priority;
    uint32_t wake;
    int sleeping;
    Mutex *waiting, *held;
};

static Task tasks[LIMIT];
static _Alignas(8) uint32_t stacks[LIMIT][256];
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

void create(void (*entry)(void), unsigned priority) {
    if (current || !entry || count == LIMIT) fault();
    Task *t = &tasks[count];
    uint32_t *frame = stacks[count++] + 256 - 16;
    frame[15] = 1u << 24;
    frame[14] = (uint32_t)entry & ~1u;
    frame[13] = (uint32_t)fault;
    t->sp = frame;
    t->base = t->priority = priority;
}

/* Scan from the successor so equal priorities rotate. */
void schedule(void) {
    unsigned i = current ? (unsigned)(current - tasks) + 1 : 0;
    Task *best = 0;
    for (unsigned n = 0; n < count; ++n) {
        if (i == count) i = 0;
        Task *t = &tasks[i++];
        if (!t->waiting && !t->sleeping && (!best || t->priority > best->priority))
            best = t;
    }
    if (!best) fault();
    current = best;
}

uint32_t now(void) { return ticks; }

void tick(void) {
    ++ticks;
    for (unsigned i = 0; i < count; ++i)
        if (tasks[i].sleeping && tasks[i].wake == ticks)
            tasks[i].sleeping = 0;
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
    if (m->owner->priority < current->priority)
        m->owner->priority = current->priority;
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
    create(idle, 0);
    schedule();
    REG(0xe000ed20) = 0x80ff0000; /* SysTick above PendSV */
    REG(0xe000e014) = 16000 - 1;
    REG(0xe000e018) = 0;
    launch();
}
