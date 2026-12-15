#include "kernel.h"

#define REG(a) (*(volatile uint32_t *)(a))
#define LED REG(0x40020c18)
#define UART REG(0x40004400)

static void print(const char *s) {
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

static Mutex resource;
static volatile unsigned stage, peer_started;
static uint32_t origin;

static void high(void) {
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
    LED = 1u << 12;
    print("PASS preemption, inheritance, handoff, round robin\r\n");
    for (;;) delay(1000);
}

static void medium(void) {
    delay(20);
    if (stage != 4) fault();
    stage = 5;
    for (;;) delay(1000);
}

static void low(void) {
    lock(&resource);
    stage = 1;
    while (now() - origin < 30) {} /* no voluntary yield */
    if (stage != 2) fault();
    stage = 3;
    unlock(&resource);
    if (stage != 5) fault();
    peer_started = 1;
    while (stage == 5) {}
    for (;;) delay(1000);
}

static void peer(void) {
    while (!peer_started) {}
    stage = 6;
    for (;;) delay(1000);
}

void reset(void) {
    extern uint32_t _load, _data, _edata, _bss, _end;
    uint32_t *src = &_load;
    for (uint32_t *p = &_data; p < &_edata;) *p++ = *src++;
    for (uint32_t *p = &_bss; p < &_end;) *p++ = 0;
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
    create(high, 3);
    create(medium, 2);
    create(low, 1);
    create(peer, 1);
    start();
}
