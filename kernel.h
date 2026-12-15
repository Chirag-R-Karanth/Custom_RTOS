#pragma once
typedef __UINT32_TYPE__ uint32_t;

typedef struct task Task;
typedef struct { Task *owner; } Mutex;  /* initialize to zero */

void create(void (*entry)(void), unsigned priority);
_Noreturn void start(void);
void delay(uint32_t ticks);
uint32_t now(void);
void lock(Mutex *m);
void unlock(Mutex *m);
_Noreturn void fault(void);
