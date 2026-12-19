#include "uniter/core.h"
#include "uniter/arch.h"
#include "uniter/drivers.h"
#include "uniter/io.h"
#include "uniter/kstring.h"
#include "uniter/mm.h"

/* 16 contiguous domains x 96 entries each = 1,536 total features */
static const char *const g_domains[UNITER_DOMAIN_COUNT] = {
    "CLI",  "MATH", "NET",  "PROC",
    "MEM",  "DEV",  "SEC",  "FS",
    "SYS",  "DBG",  "TIME", "CFG",
    "PKG",  "MON",  "DRV",  "ISO"
};

/* Implemented count per domain (matches bare-metal OS capabilities) */
static const size_t g_domain_impl[UNITER_DOMAIN_COUNT] = {
    8,  /* CLI: prompt, help, ver, echo, clear, color, history, dispatch */
    4,  /* MATH: add/sub, mul/div/mod, overflow check, int64 parser */
    0,  /* NET: planned */
    1,  /* PROC: idle halt loop */
    6,  /* MEM: E820 parser, PMM bitmap, frame alloc/free, heap, peek */
    4,  /* DEV: PCI scanner, PS/2 controller, PIT, CMOS */
    1,  /* SEC: CPU exception protection / panic dump */
    0,  /* FS: planned */
    6,  /* SYS: Long Mode, GDT/IDT, PIC, reboot, halt, CPUID */
    4,  /* DBG: COM1 serial console, register dump, CR2 fault, RDTSC */
    3,  /* TIME: PIT 100Hz ticks, uptime, CMOS RTC */
    1,  /* CFG: VGA color config */
    0,  /* PKG: planned */
    2,  /* MON: memory stats, module status */
    4,  /* DRV: VGA, COM1, PS/2 kbd, RTC */
    2   /* ISO: BIOS MBR bootsector, El Torito ISO9660 */
};

const char *uniter_domain_name(size_t domain_idx) {
    if (domain_idx >= UNITER_DOMAIN_COUNT) return "UNKNOWN";
    return g_domains[domain_idx];
}

size_t uniter_feature_total(void) {
    return UNITER_TOTAL_FEATURES;
}

size_t uniter_feature_implemented_count(void) {
    size_t sum = 0;
    for (size_t i = 0; i < UNITER_DOMAIN_COUNT; ++i) sum += g_domain_impl[i];
    return sum;
}

size_t uniter_feature_planned_count(void) {
    return UNITER_TOTAL_FEATURES - uniter_feature_implemented_count();
}

int uniter_domain_lookup(const char *domain,
                         size_t *out_start_id,
                         size_t *out_end_id,
                         size_t *out_count,
                         size_t *out_impl) {
    if (!domain) return 0;
    for (size_t i = 0; i < UNITER_DOMAIN_COUNT; ++i) {
        if (kstrcasecmp(domain, g_domains[i]) == 0) {
            if (out_start_id) *out_start_id = i * UNITER_FEATURES_PER_DOMAIN + 1;
            if (out_end_id)   *out_end_id   = (i + 1) * UNITER_FEATURES_PER_DOMAIN;
            if (out_count)    *out_count    = UNITER_FEATURES_PER_DOMAIN;
            if (out_impl)     *out_impl     = g_domain_impl[i];
            return 1;
        }
    }
    return 0;
}

void uniter_reg_init(uniter_registry_t *reg, uniter_output_fn_t out, void *user_data) {
    if (!reg) return;
    kmemset(reg, 0, sizeof(*reg));
    reg->output = out;
    reg->output_user_data = user_data;
}

int uniter_reg_register(uniter_registry_t *reg,
                        const char *name,
                        const char *usage,
                        const char *description,
                        uniter_cmd_fn_t handler) {
    if (!reg || !name || !handler || reg->command_count >= UNITER_MAX_COMMANDS) {
        return 0;
    }
    uniter_command_spec_t *spec = &reg->commands[reg->command_count++];
    spec->name = name;
    spec->usage = usage;
    spec->description = description;
    spec->handler = handler;
    return 1;
}

void uniter_reg_set_fallback(uniter_registry_t *reg, uniter_cmd_fn_t fallback) {
    if (reg) reg->fallback = fallback;
}

void uniter_reg_write(const uniter_registry_t *reg, const char *text) {
    if (reg && reg->output && text) {
        reg->output(text, reg->output_user_data);
    }
}

uniter_dispatch_result_t uniter_reg_dispatch(uniter_registry_t *reg, const char *raw_line) {
    uniter_dispatch_result_t res = {0, 0, 0};
    if (!reg || !raw_line) return res;

    const char *p = ktrim_left(raw_line);
    if (*p == '\0') {
        res.handled = 1;
        return res;
    }

    char cmd[32];
    size_t i = 0;
    while (p[i] && !kisspace(p[i]) && i + 1 < sizeof(cmd)) {
        cmd[i] = p[i];
        ++i;
    }
    cmd[i] = '\0';
    const char *args = ktrim_left(p + i);

    for (size_t c = 0; c < reg->command_count; ++c) {
        if (kstrcasecmp(cmd, reg->commands[c].name) == 0) {
            return reg->commands[c].handler(args, reg);
        }
    }

    if (reg->fallback) {
        return reg->fallback(p, reg);
    }
    return res;
}

/* 64-bit integer arithmetic parser: <num><op><num> */
uniter_calc_status_t uniter_try_calc(const char *expr, int64_t *out) {
    if (!expr || !out) return CALC_NO_MATCH;
    const char *p = ktrim_left(expr);
    int64_t a = 0, b = 0;
    const char *after_a = 0;
    int r1 = kparse_i64(p, &a, &after_a);
    if (r1 == -1) return CALC_OVERFLOW;
    if (r1 == 0) return CALC_NO_MATCH;

    p = ktrim_left(after_a);
    char op = *p;
    if (op != '+' && op != '-' && op != '*' && op != '/' && op != '%') {
        return CALC_NO_MATCH;
    }
    p = ktrim_left(p + 1);
    const char *after_b = 0;
    int r2 = kparse_i64(p, &b, &after_b);
    if (r2 == -1) return CALC_OVERFLOW;
    if (r2 == 0) return CALC_NO_MATCH;

    if (*ktrim_left(after_b) != '\0') return CALC_NO_MATCH;

    switch (op) {
        case '+':
            if (__builtin_add_overflow(a, b, out)) return CALC_OVERFLOW;
            return CALC_OK;
        case '-':
            if (__builtin_sub_overflow(a, b, out)) return CALC_OVERFLOW;
            return CALC_OK;
        case '*':
            if (__builtin_mul_overflow(a, b, out)) return CALC_OVERFLOW;
            return CALC_OK;
        case '/':
            if (b == 0) return CALC_DIV_ZERO;
            if (a == (-9223372036854775807LL - 1) && b == -1) return CALC_OVERFLOW;
            *out = a / b;
            return CALC_OK;
        case '%':
            if (b == 0) return CALC_DIV_ZERO;
            if (a == (-9223372036854775807LL - 1) && b == -1) return CALC_OVERFLOW;
            *out = a % b;
            return CALC_OK;
        default:
            return CALC_NO_MATCH;
    }
}

/* ---- Built-in Bare-Metal Command Handlers ---- */

static void reg_printf(const uniter_registry_t *reg, const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    kvsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    uniter_reg_write(reg, buf);
}

static uniter_dispatch_result_t cmd_help(const char *args, uniter_registry_t *reg) {
    (void)args;
    uniter_reg_write(reg, "UNITER OS 0.2 Commands:\n");
    for (size_t i = 0; i < reg->command_count; ++i) {
        reg_printf(reg, "  %-18s - %s\n",
                   reg->commands[i].usage,
                   reg->commands[i].description);
    }
    uniter_reg_write(reg, "  <num><op><num>     - 64-bit integer math (+, -, *, /, %)\n");
    return (uniter_dispatch_result_t){1, 0, 0};
}

static uniter_dispatch_result_t cmd_ver(const char *args, uniter_registry_t *reg) {
    (void)args;
    uniter_reg_write(reg, "UNITER OS 0.2 (x86_64 bare-metal kernel)\n");
    return (uniter_dispatch_result_t){1, 0, 0};
}

static uniter_dispatch_result_t cmd_uname(const char *args, uniter_registry_t *reg) {
    (void)args;
    reg_printf(reg, "UNITER OS 0.2 x86_64 Long Mode\n");
    reg_printf(reg, "Mode: Freestanding bare-metal (no host OS)\n");
    reg_printf(reg, "CR0=0x%llx CR3=0x%llx\n",
               (unsigned long long)read_cr0(),
               (unsigned long long)read_cr3());
    return (uniter_dispatch_result_t){1, 0, 0};
}

static uniter_dispatch_result_t cmd_cpu(const char *args, uniter_registry_t *reg) {
    (void)args;
    uint32_t eax, ebx, ecx, edx;
    char vendor[13];
    cpuid(0, 0, &eax, &ebx, &ecx, &edx);
    ((uint32_t *)vendor)[0] = ebx;
    ((uint32_t *)vendor)[1] = edx;
    ((uint32_t *)vendor)[2] = ecx;
    vendor[12] = '\0';
    reg_printf(reg, "Vendor: %s\n", vendor);

    /* Brand string if supported */
    cpuid(0x80000000, 0, &eax, &ebx, &ecx, &edx);
    if (eax >= 0x80000004) {
        char brand[49];
        for (uint32_t i = 0; i < 3; ++i) {
            cpuid(0x80000002 + i, 0,
                  (uint32_t *)(brand + i * 16 + 0),
                  (uint32_t *)(brand + i * 16 + 4),
                  (uint32_t *)(brand + i * 16 + 8),
                  (uint32_t *)(brand + i * 16 + 12));
        }
        brand[48] = '\0';
        reg_printf(reg, "Model : %s\n", ktrim_left(brand));
    }

    cpuid(1, 0, &eax, &ebx, &ecx, &edx);
    reg_printf(reg, "Flags :");
    if (edx & (1U << 0))  uniter_reg_write(reg, " FPU");
    if (edx & (1U << 4))  uniter_reg_write(reg, " TSC");
    if (edx & (1U << 6))  uniter_reg_write(reg, " PAE");
    if (edx & (1U << 9))  uniter_reg_write(reg, " APIC");
    if (edx & (1U << 23)) uniter_reg_write(reg, " MMX");
    if (edx & (1U << 25)) uniter_reg_write(reg, " SSE");
    if (edx & (1U << 26)) uniter_reg_write(reg, " SSE2");
    if (ecx & (1U << 0))  uniter_reg_write(reg, " SSE3");
    if (ecx & (1U << 28)) uniter_reg_write(reg, " AVX");
    if (ecx & (1U << 31)) uniter_reg_write(reg, " HYPERVISOR");
    uniter_reg_write(reg, " LM\n");
    return (uniter_dispatch_result_t){1, 0, 0};
}

static uniter_dispatch_result_t cmd_mem(const char *args, uniter_registry_t *reg) {
    (void)args;
    uint32_t cnt = pmm_e820_count();
    const e820_entry_t *entries = pmm_e820_entries();
    reg_printf(reg, "BIOS E820 Memory Map (%u entries):\n", (unsigned)cnt);
    for (uint32_t i = 0; i < cnt; ++i) {
        const char *kind = (entries[i].type == 1) ? "USABLE" :
                           (entries[i].type == 2) ? "RESERVED" :
                           (entries[i].type == 3) ? "ACPI_RECL" :
                           (entries[i].type == 4) ? "ACPI_NVS" : "OTHER";
        reg_printf(reg, "  [%u] 0x%08llx - 0x%08llx  (%llu KiB) %s\n",
                   (unsigned)i,
                   (unsigned long long)entries[i].base,
                   (unsigned long long)(entries[i].base + entries[i].length),
                   (unsigned long long)(entries[i].length / 1024ULL),
                   kind);
    }
    reg_printf(reg, "Usable RAM : %llu MiB (%llu KiB)\n",
               (unsigned long long)(pmm_usable_bytes() / (1024ULL * 1024ULL)),
               (unsigned long long)(pmm_usable_bytes() / 1024ULL));
    reg_printf(reg, "PMM Frames : %llu total | %llu used | %llu free (4 KiB/frame)\n",
               (unsigned long long)pmm_total_frames(),
               (unsigned long long)pmm_used_frames(),
               (unsigned long long)pmm_free_frames());
    reg_printf(reg, "Kernel Heap: %u bytes total | %u used | %u free\n",
               (unsigned)heap_total_bytes(),
               (unsigned)heap_used_bytes(),
               (unsigned)heap_free_bytes());
    return (uniter_dispatch_result_t){1, 0, 0};
}

static uniter_dispatch_result_t cmd_lspci(const char *args, uniter_registry_t *reg) {
    (void)args;
    pci_device_t devs[32];
    size_t n = pci_scan(devs, 32);
    reg_printf(reg, "PCI Devices Detected (%u):\n", (unsigned)n);
    for (size_t i = 0; i < n; ++i) {
        reg_printf(reg, "  %02x:%02x.%x  %04x:%04x  %s (class 0x%02x:%02x)\n",
                   (unsigned)devs[i].bus,
                   (unsigned)devs[i].slot,
                   (unsigned)devs[i].func,
                   (unsigned)devs[i].vendor_id,
                   (unsigned)devs[i].device_id,
                   pci_class_name(devs[i].class_code),
                   (unsigned)devs[i].class_code,
                   (unsigned)devs[i].subclass);
    }
    return (uniter_dispatch_result_t){1, 0, 0};
}

static uniter_dispatch_result_t cmd_time(const char *args, uniter_registry_t *reg) {
    (void)args;
    rtc_time_t t;
    rtc_read(&t);
    reg_printf(reg, "CMOS RTC: %04u-%02u-%02u %02u:%02u:%02u UTC\n",
               (unsigned)t.year, (unsigned)t.month, (unsigned)t.day,
               (unsigned)t.hour, (unsigned)t.minute, (unsigned)t.second);
    return (uniter_dispatch_result_t){1, 0, 0};
}

static uniter_dispatch_result_t cmd_uptime(const char *args, uniter_registry_t *reg) {
    (void)args;
    uint64_t secs = pit_seconds();
    uint64_t h = secs / 3600ULL;
    uint64_t m = (secs % 3600ULL) / 60ULL;
    uint64_t s = secs % 60ULL;
    reg_printf(reg, "Uptime: %02llu:%02llu:%02llu (%llu PIT ticks, RDTSC=0x%llx)\n",
               (unsigned long long)h, (unsigned long long)m, (unsigned long long)s,
               (unsigned long long)pit_ticks(),
               (unsigned long long)rdtsc());
    return (uniter_dispatch_result_t){1, 0, 0};
}

static uniter_dispatch_result_t cmd_modules(const char *args, uniter_registry_t *reg) {
    (void)args;
    if (!reg->modules) {
        uniter_reg_write(reg, "No module manager attached.\n");
        return (uniter_dispatch_result_t){1, 0, 0};
    }
    reg_printf(reg, "Registered Kernel Modules (%u):\n", (unsigned)reg->modules->count);
    for (size_t i = 0; i < reg->modules->count; ++i) {
        const uniter_module_t *m = reg->modules->items[i];
        reg_printf(reg, "  [%u] %-16s %s\n",
                   (unsigned)(i + 1),
                   m->name,
                   m->active ? "ACTIVE" : "INACTIVE");
    }
    return (uniter_dispatch_result_t){1, 0, 0};
}

static uniter_dispatch_result_t cmd_features(const char *args, uniter_registry_t *reg) {
    if (!args || *args == '\0') {
        reg_printf(reg, "%u\n", (unsigned)uniter_feature_total());
        return (uniter_dispatch_result_t){1, 0, 0};
    }
    if (kstrcasecmp(args, "summary") == 0) {
        reg_printf(reg, "Total: %u | Implemented: %u | Planned: %u\n",
                   (unsigned)uniter_feature_total(),
                   (unsigned)uniter_feature_implemented_count(),
                   (unsigned)uniter_feature_planned_count());
        return (uniter_dispatch_result_t){1, 0, 0};
    }
    if (kstrcasecmp(args, "domains") == 0) {
        uniter_reg_write(reg, "16 Domains (96 entries each):\n");
        for (size_t i = 0; i < UNITER_DOMAIN_COUNT; ++i) {
            size_t s = i * UNITER_FEATURES_PER_DOMAIN + 1;
            size_t e = (i + 1) * UNITER_FEATURES_PER_DOMAIN;
            reg_printf(reg, "  %-4s (%4u..%4u)  implemented: %u\n",
                       uniter_domain_name(i), (unsigned)s, (unsigned)e,
                       (unsigned)g_domain_impl[i]);
        }
        return (uniter_dispatch_result_t){1, 0, 0};
    }
    size_t start_id = 0, end_id = 0, count = 0, impl = 0;
    if (uniter_domain_lookup(args, &start_id, &end_id, &count, &impl)) {
        reg_printf(reg, "%s: %u entries (IDs %u..%u, implemented: %u, planned: %u)\n",
                   args, (unsigned)count, (unsigned)start_id, (unsigned)end_id,
                   (unsigned)impl, (unsigned)(count - impl));
        return (uniter_dispatch_result_t){1, 0, 0};
    }
    uniter_reg_write(reg, "Usage: features [summary | domains | <domain>]\n");
    return (uniter_dispatch_result_t){1, 0, 0};
}

static uniter_dispatch_result_t cmd_clear(const char *args, uniter_registry_t *reg) {
    (void)args; (void)reg;
    vga_clear();
    return (uniter_dispatch_result_t){1, 0, 0};
}

static uniter_dispatch_result_t cmd_echo(const char *args, uniter_registry_t *reg) {
    if (args) uniter_reg_write(reg, args);
    uniter_reg_write(reg, "\n");
    return (uniter_dispatch_result_t){1, 0, 0};
}

static uniter_dispatch_result_t cmd_color(const char *args, uniter_registry_t *reg) {
    int64_t fg = 7, bg = 0;
    const char *p = 0;
    if (!args || kparse_i64(args, &fg, &p) != 1) {
        uniter_reg_write(reg, "Usage: color <fg 0..15> [bg 0..15]\n");
        return (uniter_dispatch_result_t){1, 0, 0};
    }
    if (p && *ktrim_left(p) != '\0') {
        if (kparse_i64(p, &bg, 0) != 1) bg = 0;
    }
    if (fg < 0 || fg > 15 || bg < 0 || bg > 15) {
        uniter_reg_write(reg, "Color range must be 0..15.\n");
        return (uniter_dispatch_result_t){1, 0, 0};
    }
    vga_set_color((uint8_t)fg, (uint8_t)bg);
    reg_printf(reg, "VGA color set to fg=%d bg=%d\n", (int)fg, (int)bg);
    return (uniter_dispatch_result_t){1, 0, 0};
}

static uniter_dispatch_result_t cmd_peek(const char *args, uniter_registry_t *reg) {
    uint64_t addr = 0;
    if (!args || !kparse_u64_hex(args, &addr)) {
        uniter_reg_write(reg, "Usage: peek <hex_addr> (e.g. peek 0xB8000)\n");
        return (uniter_dispatch_result_t){1, 0, 0};
    }
    if (addr >= 0x40000000ULL) {
        uniter_reg_write(reg, "Address outside identity-mapped 1 GiB window.\n");
        return (uniter_dispatch_result_t){1, 0, 0};
    }
    uint64_t val = *(const volatile uint64_t *)(uintptr_t)addr;
    reg_printf(reg, "[0x%llx] = 0x%016llx\n",
               (unsigned long long)addr, (unsigned long long)val);
    return (uniter_dispatch_result_t){1, 0, 0};
}

static uniter_dispatch_result_t cmd_reboot(const char *args, uniter_registry_t *reg) {
    (void)args; (void)reg;
    system_reboot();
    return (uniter_dispatch_result_t){1, 1, 0};
}

static uniter_dispatch_result_t cmd_halt(const char *args, uniter_registry_t *reg) {
    (void)args;
    uniter_reg_write(reg, "Halting UNITER OS...\n");
    return (uniter_dispatch_result_t){1, 1, 0};
}

static uniter_dispatch_result_t fallback_math(const char *input, uniter_registry_t *reg) {
    int64_t result = 0;
    uniter_calc_status_t st = uniter_try_calc(input, &result);
    if (st == CALC_OK) {
        reg_printf(reg, "%lld\n", (long long)result);
        return (uniter_dispatch_result_t){1, 0, 0};
    }
    if (st == CALC_DIV_ZERO) {
        uniter_reg_write(reg, "Error: division by zero\n");
        return (uniter_dispatch_result_t){1, 0, 0};
    }
    if (st == CALC_OVERFLOW) {
        uniter_reg_write(reg, "Error: integer overflow\n");
        return (uniter_dispatch_result_t){1, 0, 0};
    }
    return (uniter_dispatch_result_t){0, 0, 0};
}

void uniter_register_default_commands(uniter_registry_t *reg) {
    if (!reg) return;
    uniter_reg_register(reg, "help",     "help",              "List available commands",            cmd_help);
    uniter_reg_register(reg, "ver",      "ver",               "Show kernel version",                cmd_ver);
    uniter_reg_register(reg, "uname",    "uname",             "Show architecture and CPU mode",     cmd_uname);
    uniter_reg_register(reg, "cpu",      "cpu",               "Query real CPUID vendor/flags",      cmd_cpu);
    uniter_reg_register(reg, "mem",      "mem",               "Show E820 RAM, PMM, and heap stats", cmd_mem);
    uniter_reg_register(reg, "lspci",    "lspci",             "Scan real PCI bus devices",          cmd_lspci);
    uniter_reg_register(reg, "time",     "time",              "Read hardware CMOS RTC clock",       cmd_time);
    uniter_reg_register(reg, "date",     "date",              "Alias for time",                     cmd_time);
    uniter_reg_register(reg, "uptime",   "uptime",            "Show PIT uptime and RDTSC",          cmd_uptime);
    uniter_reg_register(reg, "modules",  "modules",           "List registered kernel modules",     cmd_modules);
    uniter_reg_register(reg, "features", "features [arg]",    "Query 1,536-entry feature catalog",  cmd_features);
    uniter_reg_register(reg, "clear",    "clear",             "Clear VGA screen (or Ctrl+L)",       cmd_clear);
    uniter_reg_register(reg, "echo",     "echo <text>",       "Print text to console",              cmd_echo);
    uniter_reg_register(reg, "color",    "color <fg> [bg]",   "Set VGA text color (0..15)",         cmd_color);
    uniter_reg_register(reg, "peek",     "peek <hex_addr>",   "Read 64-bit value at phys address",  cmd_peek);
    uniter_reg_register(reg, "reboot",   "reboot",            "Reboot hardware via keyboard ctrl",  cmd_reboot);
    uniter_reg_register(reg, "halt",     "halt",              "Cleanly shut down and halt CPU",     cmd_halt);
    uniter_reg_register(reg, "exit",     "exit",              "Alias for halt",                     cmd_halt);
    uniter_reg_set_fallback(reg, fallback_math);
}
