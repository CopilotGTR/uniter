#include "uniter/arch.h"
#include "uniter/io.h"
#include "uniter/kstring.h"

#define IDT_ENTRIES 256

typedef struct {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  ist;
    uint8_t  type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t zero;
} __attribute__((packed)) idt_entry_t;

typedef struct {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) idt_ptr_t;

static idt_entry_t idt[IDT_ENTRIES];
static idt_ptr_t idtr;
static irq_handler_t irq_handlers[16];

extern void isr0(void);  extern void isr1(void);  extern void isr2(void);  extern void isr3(void);
extern void isr4(void);  extern void isr5(void);  extern void isr6(void);  extern void isr7(void);
extern void isr8(void);  extern void isr9(void);  extern void isr10(void); extern void isr11(void);
extern void isr12(void); extern void isr13(void); extern void isr14(void); extern void isr15(void);
extern void isr16(void); extern void isr17(void); extern void isr18(void); extern void isr19(void);
extern void isr20(void); extern void isr21(void); extern void isr22(void); extern void isr23(void);
extern void isr24(void); extern void isr25(void); extern void isr26(void); extern void isr27(void);
extern void isr28(void); extern void isr29(void); extern void isr30(void); extern void isr31(void);

extern void irq0(void);  extern void irq1(void);  extern void irq2(void);  extern void irq3(void);
extern void irq4(void);  extern void irq5(void);  extern void irq6(void);  extern void irq7(void);
extern void irq8(void);  extern void irq9(void);  extern void irq10(void); extern void irq11(void);
extern void irq12(void); extern void irq13(void); extern void irq14(void); extern void irq15(void);

static const char *const exception_names[32] = {
    "Divide-by-zero Error", "Debug", "Non-maskable Interrupt", "Breakpoint",
    "Overflow", "Bound Range Exceeded", "Invalid Opcode", "Device Not Available",
    "Double Fault", "Coprocessor Segment Overrun", "Invalid TSS", "Segment Not Present",
    "Stack-Segment Fault", "General Protection Fault", "Page Fault", "Reserved",
    "x87 Floating-Point Exception", "Alignment Check", "Machine Check", "SIMD Exception",
    "Virtualization Exception", "Control Protection", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Hypervisor Injection", "VMM Communication", "Security Exception", "Reserved"
};

static void idt_set_gate(uint8_t vec, uint64_t handler, uint16_t sel, uint8_t flags) {
    idt[vec].offset_low  = (uint16_t)(handler & 0xFFFF);
    idt[vec].selector    = sel;
    idt[vec].ist         = 0;
    idt[vec].type_attr   = flags;
    idt[vec].offset_mid  = (uint16_t)((handler >> 16) & 0xFFFF);
    idt[vec].offset_high = (uint32_t)((handler >> 32) & 0xFFFFFFFF);
    idt[vec].zero        = 0;
}

void pic_remap(void) {
    uint8_t a1 = inb(0x21);
    uint8_t a2 = inb(0xA1);
    (void)a1; (void)a2;

    outb(0x20, 0x11); io_wait();
    outb(0xA0, 0x11); io_wait();
    outb(0x21, 0x20); io_wait(); /* Master PIC offset = 32 */
    outb(0xA1, 0x28); io_wait(); /* Slave PIC offset  = 40 */
    outb(0x21, 0x04); io_wait();
    outb(0xA1, 0x02); io_wait();
    outb(0x21, 0x01); io_wait();
    outb(0xA1, 0x01); io_wait();

    /* Unmask IRQ0 (PIT timer) and IRQ1 (PS/2 keyboard); mask others initially */
    outb(0x21, 0xFC);
    outb(0xA1, 0xFF);
}

void irq_register(uint8_t irq, irq_handler_t handler) {
    if (irq < 16) {
        irq_handlers[irq] = handler;
    }
}

void idt_init(void) {
    kmemset(idt, 0, sizeof(idt));
    kmemset(irq_handlers, 0, sizeof(irq_handlers));

    void (*const isrs[32])(void) = {
        isr0, isr1, isr2, isr3, isr4, isr5, isr6, isr7,
        isr8, isr9, isr10, isr11, isr12, isr13, isr14, isr15,
        isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23,
        isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31
    };
    for (uint8_t i = 0; i < 32; ++i) {
        idt_set_gate(i, (uint64_t)(uintptr_t)isrs[i], 0x18, 0x8E);
    }

    void (*const irqs[16])(void) = {
        irq0, irq1, irq2, irq3, irq4, irq5, irq6, irq7,
        irq8, irq9, irq10, irq11, irq12, irq13, irq14, irq15
    };
    for (uint8_t i = 0; i < 16; ++i) {
        idt_set_gate((uint8_t)(32 + i), (uint64_t)(uintptr_t)irqs[i], 0x18, 0x8E);
    }

    pic_remap();

    idtr.limit = (uint16_t)(sizeof(idt) - 1);
    idtr.base  = (uint64_t)(uintptr_t)&idt[0];
    __asm__ volatile ("lidt %0" : : "m"(idtr));
}

void isr_dispatch(interrupt_frame_t *frame) {
    if (frame->int_no < 32) {
        kprintf("\n[KERNEL PANIC] Exception #%u: %s\n",
                (unsigned)frame->int_no, exception_names[frame->int_no]);
        kprintf("  ERR=0x%llx  RIP=0x%llx  CS=0x%llx  RFLAGS=0x%llx\n",
                (unsigned long long)frame->err_code,
                (unsigned long long)frame->rip,
                (unsigned long long)frame->cs,
                (unsigned long long)frame->rflags);
        if (frame->int_no == 14) {
            kprintf("  CR2=0x%llx (faulting address)\n",
                    (unsigned long long)read_cr2());
        }
        kprintf("  RAX=0x%llx RBX=0x%llx RCX=0x%llx RDX=0x%llx\n",
                (unsigned long long)frame->rax,
                (unsigned long long)frame->rbx,
                (unsigned long long)frame->rcx,
                (unsigned long long)frame->rdx);
        kputs("System halted.\n");
        for (;;) {
            cpu_cli();
            cpu_hlt();
        }
    }

    if (frame->int_no >= 32 && frame->int_no < 48) {
        uint8_t irq = (uint8_t)(frame->int_no - 32);
        if (irq_handlers[irq]) {
            irq_handlers[irq](frame);
        }
        if (irq >= 8) {
            outb(0xA0, 0x20);
        }
        outb(0x20, 0x20);
    }
}

void system_reboot(void) {
    kputs("Rebooting hardware...\n");
    cpu_cli();
    /* Pulse CPU reset line through PS/2 keyboard controller */
    uint8_t good = 0x02;
    for (int i = 0; i < 100000 && (good & 0x02); ++i) {
        good = inb(0x64);
    }
    outb(0x64, 0xFE);
    /* Fallback: triple fault via empty IDT */
    idt_ptr_t null_idt = {0, 0};
    __asm__ volatile ("lidt %0; int $3" : : "m"(null_idt));
    for (;;) {
        cpu_hlt();
    }
}
