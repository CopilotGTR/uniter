#include "uniter/arch.h"
#include "uniter/io.h"

static volatile uint64_t g_ticks = 0;
static uint32_t g_hz = 100;

static void pit_irq(interrupt_frame_t *frame) {
    (void)frame;
    g_ticks++;
}

void pit_init(uint32_t hz) {
    if (hz == 0) hz = 100;
    g_hz = hz;
    uint32_t divisor = 1193182U / hz;
    if (divisor == 0) divisor = 1;
    if (divisor > 65535) divisor = 65535;

    irq_register(0, pit_irq);
    outb(0x43, 0x36); /* channel 0, lobyte/hibyte, rate generator */
    outb(0x40, (uint8_t)(divisor & 0xFF));
    outb(0x40, (uint8_t)((divisor >> 8) & 0xFF));
}

uint64_t pit_ticks(void) {
    return g_ticks;
}

uint64_t pit_seconds(void) {
    return g_ticks / g_hz;
}

void pit_sleep_ms(uint64_t ms) {
    uint64_t wait_ticks = (ms * g_hz) / 1000ULL;
    if (wait_ticks == 0) wait_ticks = 1;
    uint64_t target = g_ticks + wait_ticks;
    while (g_ticks < target) {
        cpu_hlt();
    }
}
