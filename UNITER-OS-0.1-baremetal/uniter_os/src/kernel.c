#include "uniter/arch.h"
#include "uniter/core.h"
#include "uniter/drivers.h"
#include "uniter/io.h"
#include "uniter/kstring.h"
#include "uniter/mm.h"

/* 256 KiB kernel heap at identity-mapped physical address 0x200000 */
#define KERNEL_HEAP_BASE ((void *)0x200000)
#define KERNEL_HEAP_SIZE (256UL * 1024UL)

static void console_write(const char *text, void *user_data) {
    (void)user_data;
    kputs(text);
}

static int console_read(char *out_line, size_t max_len, void *user_data) {
    (void)user_data;
    return read_line_interactive(out_line, max_len);
}

static uniter_registry_t g_registry;
static uniter_module_manager_t g_modmgr;

static uniter_dispatch_result_t registry_dispatch(const char *input, void *user_data) {
    (void)user_data;
    return uniter_reg_dispatch(&g_registry, input);
}

/* Kernel lifecycle modules */
static int mod_serial_init(void) { serial_init(); return 1; }
static void mod_serial_stop(void) {}

static int mod_idt_init(void) { idt_init(); return 1; }
static void mod_idt_stop(void) {}

static int mod_pit_init(void) { pit_init(100); return 1; }
static void mod_pit_stop(void) {}

static int mod_kbd_init(void) { keyboard_init(); return 1; }
static void mod_kbd_stop(void) {}

static int mod_pmm_init(void) { pmm_init(); return 1; }
static void mod_pmm_stop(void) {}

static int mod_heap_init(void) { heap_init(KERNEL_HEAP_BASE, KERNEL_HEAP_SIZE); return 1; }
static void mod_heap_stop(void) {}

static uniter_module_t m_serial = { "uart-com1", mod_serial_init, mod_serial_stop, 0 };
static uniter_module_t m_idt    = { "idt-pic64", mod_idt_init,    mod_idt_stop,    0 };
static uniter_module_t m_pit    = { "pit-100hz", mod_pit_init,    mod_pit_stop,    0 };
static uniter_module_t m_kbd    = { "ps2-kbd",   mod_kbd_init,    mod_kbd_stop,    0 };
static uniter_module_t m_pmm    = { "e820-pmm",  mod_pmm_init,    mod_pmm_stop,    0 };
static uniter_module_t m_heap   = { "kheap",     mod_heap_init,   mod_heap_stop,   0 };

void kernel_main(void) {
    vga_init();

    uniter_mm_init(&g_modmgr);
    uniter_mm_register(&g_modmgr, &m_serial);
    uniter_mm_register(&g_modmgr, &m_idt);
    uniter_mm_register(&g_modmgr, &m_pit);
    uniter_mm_register(&g_modmgr, &m_kbd);
    uniter_mm_register(&g_modmgr, &m_pmm);
    uniter_mm_register(&g_modmgr, &m_heap);

    if (!uniter_mm_initialize_all(&g_modmgr)) {
        kputs("[FATAL] Module initialization failed. System halted.\n");
        for (;;) { cpu_cli(); cpu_hlt(); }
    }

    /* Enable hardware interrupts (IRQ0 timer + IRQ1 keyboard) */
    cpu_sti();

    /* Boot banner */
    vga_set_color(VGA_LIGHT_CYAN, VGA_BLACK);
    kputs("============================================================\n");
    kputs("  UNITER OS 0.2  |  x86_64 Bare-Metal Kernel (Long Mode)\n");
    kputs("============================================================\n");
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);

    kprintf("[OK] Boot: BIOS MBR -> 32-bit PM -> 64-bit Long Mode\n");
    kprintf("[OK] Console: VGA 80x25 (0xB8000) | COM1 UART: %s\n",
            serial_enabled() ? "ACTIVE (0x3F8)" : "NOT PRESENT");
    kprintf("[OK] Memory : %llu MiB usable (%u E820 regions, %llu free 4K frames)\n",
            (unsigned long long)(pmm_usable_bytes() / (1024ULL * 1024ULL)),
            (unsigned)pmm_e820_count(),
            (unsigned long long)pmm_free_frames());
    kprintf("[OK] Modules: %u active | Catalog: %u features (%u implemented)\n",
            (unsigned)g_modmgr.count,
            (unsigned)uniter_feature_total(),
            (unsigned)uniter_feature_implemented_count());
    kputs("Type 'help' for commands, 'halt' to stop.\n\n");

    uniter_reg_init(&g_registry, console_write, 0);
    g_registry.modules = &g_modmgr;
    uniter_register_default_commands(&g_registry);

    uniter_kernel_config_t cfg;
    cfg.prompt     = "D:> ";
    cfg.halt_token = "HALT";
    cfg.dispatch   = registry_dispatch;
    cfg.user_data  = 0;
    cfg.write_text = console_write;
    cfg.read_line  = console_read;

    uniter_core_run(&cfg);

    /* Clean reverse-order module shutdown */
    uniter_mm_shutdown_all(&g_modmgr);
    kputs("All modules stopped cleanly. CPU halted.\n");
    for (;;) {
        cpu_cli();
        cpu_hlt();
    }
}
