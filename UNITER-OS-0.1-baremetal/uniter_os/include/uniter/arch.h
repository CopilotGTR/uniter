#ifndef UNITER_ARCH_H
#define UNITER_ARCH_H

#include <stdint.h>

typedef struct {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rdi, rsi, rbp, rbx, rdx, rcx, rax;
    uint64_t int_no, err_code;
    uint64_t rip, cs, rflags, rsp, ss;
} __attribute__((packed)) interrupt_frame_t;

typedef void (*irq_handler_t)(interrupt_frame_t *frame);

void idt_init(void);
void pic_remap(void);
void irq_register(uint8_t irq, irq_handler_t handler);
void isr_dispatch(interrupt_frame_t *frame);

void pit_init(uint32_t hz);
uint64_t pit_ticks(void);
uint64_t pit_seconds(void);
void pit_sleep_ms(uint64_t ms);

void system_reboot(void);

#endif
