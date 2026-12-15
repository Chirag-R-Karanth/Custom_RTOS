/* Time an equal-priority yield and dispatch. Keep UART outside the sample. */
#ifdef FREERTOS
#include "FreeRTOS.h"
#include "task.h"
extern void print(const char *);
extern _Noreturn void fault(void);
#define ENTRY(name) static void name(void *arg __attribute__((unused)))
#define YIELD() taskYIELD()
#else
#include "kernel.h"
#define ENTRY(name) static void name(void)
#define YIELD() delay(0)
#endif

#define REG(a) (*(volatile uint32_t *)(a))
#define CYCLES REG(0xe0001004)
static volatile uint32_t stamp;
static volatile unsigned pending;

static void number(unsigned n) {
    char buf[12], *p = buf + sizeof buf;
    *--p = 0;
    do { *--p = '0' + n % 10; } while ((n /= 10));
    print(p);
}

ENTRY(sender) {
    for (;;) {
        if (!pending) {
            stamp = CYCLES;
            pending = 1;
        }
        YIELD();
    }
}

ENTRY(receiver) {
    unsigned min = ~0u, max = 0, sum = 0, samples = 0;
    while (samples < 1000) {
        uint32_t end = CYCLES;
        if (pending) {
            uint32_t elapsed = end - stamp;
            pending = 0;
            if (elapsed < min) min = elapsed;
            if (elapsed > max) max = elapsed;
            sum += elapsed;
            ++samples;
        }
        YIELD();
    }
    print("PASS 1000 handoffs ");
    if (max && CYCLES) {
        print("cycles min/mean/max ");
        number(min);
        print("/");
        number(sum / samples);
        print("/");
        number(max);
    } else print("DWT unavailable");
    print("\r\n");
    for (;;) {}
}

void benchmark(void) {
    REG(0xe000edfc) |= 1u << 24;
    CYCLES = 0;
    REG(0xe0001000) |= 1;
    __asm volatile("dsb; isb" ::: "memory");
#ifdef FREERTOS
    print("FreeRTOS V11.1.0\r\n");
    if (xTaskCreate(sender, "send", 256, 0, 2, 0) != pdPASS ||
        xTaskCreate(receiver, "recv", 256, 0, 2, 0) != pdPASS) fault();
    vTaskStartScheduler();
#else
    print("Custom RTOS\r\n");
    create(sender, 2);
    create(receiver, 2);
    start();
#endif
}
