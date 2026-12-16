#pragma once
typedef __UINT32_TYPE__ uint32_t;

typedef struct task Task;
typedef struct { Task *owner; } Mutex;  /* initialize to zero */

Task *create(void (*entry)(void), unsigned priority);
_Noreturn void start(void);
void delay(uint32_t ticks);
uint32_t now(void);
void lock(Mutex *m);
void unlock(Mutex *m);
_Noreturn void fault(void);

void suspend(Task *t);
void resume(Task *t);
_Noreturn void task_exit(void);

typedef struct { unsigned count, limit; } Semaphore;
typedef struct { uint32_t data[8]; unsigned head, used; } Queue;
typedef struct { uint32_t bits; } Events;
typedef struct { Events *target; uint32_t bits, due, period; } Timer;

void take(Semaphore *s);
/* Return 1 on success or 0 on timeout. Zero ticks polls once.
   receive_for requires writable storage and leaves it unchanged on timeout. */
int take_for(Semaphore *s, uint32_t timeout);
int send_for(Queue *q, uint32_t value, uint32_t timeout);
int receive_for(Queue *q, uint32_t *out, uint32_t timeout);
int give(Semaphore *s);
void send(Queue *q, uint32_t value);
uint32_t receive(Queue *q);
void signal_events(Events *e, uint32_t bits);
uint32_t wait_any(Events *e, uint32_t mask);
/* Consume matching bits or return zero on timeout. Zero ticks polls once. */
uint32_t wait_any_for(Events *e, uint32_t mask, uint32_t timeout);
void arm_timer(Timer *timer, Events *e, uint32_t bits, uint32_t after, uint32_t period);
void cancel_timer(Timer *timer);
void print(const char *s);
