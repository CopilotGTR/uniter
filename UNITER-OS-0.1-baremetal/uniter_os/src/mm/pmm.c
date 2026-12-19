#include "uniter/mm.h"
#include "uniter/kstring.h"

#define E820_COUNT_ADDR   ((const volatile uint32_t *)0x0500)
#define E820_ENTRIES_ADDR ((const volatile e820_entry_t *)0x0508)
#define MAX_E820_ENTRIES  32

/* Track up to 256 MiB in 4 KiB frames (65536 frames = 8 KiB per bitmap) */
#define PMM_MAX_FRAMES    65536ULL
static uint64_t g_bitmap[PMM_MAX_FRAMES / 64];          /* 1 = allocated/unavailable */
static uint64_t g_reserved_bitmap[PMM_MAX_FRAMES / 64]; /* 1 = permanently reserved (never freeable) */

static e820_entry_t g_e820[MAX_E820_ENTRIES];
static uint32_t g_e820_count = 0;

static uint64_t g_total_bytes = 0;
static uint64_t g_usable_bytes = 0;
static uint64_t g_total_frames = 0;
static uint64_t g_used_frames = 0;

extern uint8_t _kernel_end[];

static inline void bm_set(uint64_t *bm, uint64_t frame) {
    if (frame < PMM_MAX_FRAMES) {
        bm[frame / 64] |= (1ULL << (frame % 64));
    }
}

static inline void bm_clear(uint64_t *bm, uint64_t frame) {
    if (frame < PMM_MAX_FRAMES) {
        bm[frame / 64] &= ~(1ULL << (frame % 64));
    }
}

static inline int bm_test(const uint64_t *bm, uint64_t frame) {
    if (frame >= PMM_MAX_FRAMES) return 1;
    return (bm[frame / 64] & (1ULL << (frame % 64))) != 0;
}

static void pmm_mark_reserved(uint64_t start_frame, uint64_t end_frame) {
    if (end_frame > PMM_MAX_FRAMES) end_frame = PMM_MAX_FRAMES;
    for (uint64_t f = start_frame; f < end_frame; ++f) {
        bm_set(g_bitmap, f);
        bm_set(g_reserved_bitmap, f);
    }
}

void pmm_init_from_map(uint32_t count, const e820_entry_t *entries, uint64_t kernel_end_addr) {
    /* Start with all frames marked used AND reserved */
    kmemset(g_bitmap, 0xFF, sizeof(g_bitmap));
    kmemset(g_reserved_bitmap, 0xFF, sizeof(g_reserved_bitmap));
    g_total_bytes = 0;
    g_usable_bytes = 0;
    g_total_frames = 0;
    g_used_frames = 0;

    if (count > MAX_E820_ENTRIES) count = MAX_E820_ENTRIES;
    g_e820_count = count;

    uint64_t highest = 0;
    for (uint32_t i = 0; i < count; ++i) {
        g_e820[i] = entries[i];
        uint64_t end = g_e820[i].base + g_e820[i].length;
        if (end > highest) highest = end;
        if (g_e820[i].type == 1) {
            g_usable_bytes += g_e820[i].length;
            uint64_t start_f = (g_e820[i].base + PAGE_SIZE - 1) / PAGE_SIZE;
            uint64_t end_f   = end / PAGE_SIZE;
            if (end_f > PMM_MAX_FRAMES) end_f = PMM_MAX_FRAMES;
            for (uint64_t f = start_f; f < end_f; ++f) {
                bm_clear(g_bitmap, f);
                bm_clear(g_reserved_bitmap, f);
            }
        }
    }

    /* Re-apply non-usable E820 regions so overlapping entries stay reserved */
    for (uint32_t i = 0; i < count; ++i) {
        if (g_e820[i].type != 1) {
            uint64_t start_f = g_e820[i].base / PAGE_SIZE;
            uint64_t end_f   = (g_e820[i].base + g_e820[i].length + PAGE_SIZE - 1) / PAGE_SIZE;
            pmm_mark_reserved(start_f, end_f);
        }
    }

    g_total_bytes = highest;
    g_total_frames = highest / PAGE_SIZE;
    if (g_total_frames > PMM_MAX_FRAMES) g_total_frames = PMM_MAX_FRAMES;

    /* Reserve low 1 MiB (IVT, BIOS data, E820 map, page tables, kernel, VGA) */
    pmm_mark_reserved(0, 256);

    /* Reserve kernel image up to _kernel_end */
    uint64_t kend = (kernel_end_addr + PAGE_SIZE - 1) / PAGE_SIZE;
    pmm_mark_reserved(0, kend);

    /* Reserve kernel heap window 0x200000..0x240000 */
    pmm_mark_reserved(0x200000ULL / PAGE_SIZE, 0x240000ULL / PAGE_SIZE);

    /* Count used frames within tracked range */
    uint64_t used = 0;
    for (uint64_t f = 0; f < g_total_frames; ++f) {
        if (bm_test(g_bitmap, f)) used++;
    }
    g_used_frames = used;
}

void pmm_init(void) {
    uint32_t cnt = *E820_COUNT_ADDR;
    if (cnt > MAX_E820_ENTRIES) cnt = MAX_E820_ENTRIES;
    e820_entry_t tmp[MAX_E820_ENTRIES];
    for (uint32_t i = 0; i < cnt; ++i) {
        tmp[i] = E820_ENTRIES_ADDR[i];
    }
    pmm_init_from_map(cnt, tmp, (uint64_t)(uintptr_t)_kernel_end);
}

uint64_t pmm_total_bytes(void)  { return g_total_bytes; }
uint64_t pmm_usable_bytes(void) { return g_usable_bytes; }
uint64_t pmm_total_frames(void) { return g_total_frames; }
uint64_t pmm_used_frames(void)  { return g_used_frames; }
uint64_t pmm_free_frames(void)  { return g_total_frames > g_used_frames ? (g_total_frames - g_used_frames) : 0; }
uint32_t pmm_e820_count(void)   { return g_e820_count; }
const e820_entry_t *pmm_e820_entries(void) { return g_e820; }

int pmm_is_frame_reserved(uint64_t phys_addr) {
    uint64_t f = phys_addr / PAGE_SIZE;
    if (f >= g_total_frames) return 1;
    return bm_test(g_reserved_bitmap, f);
}

uint64_t pmm_alloc_frame(void) {
    for (uint64_t f = 0; f < g_total_frames; ++f) {
        if (!bm_test(g_reserved_bitmap, f) && !bm_test(g_bitmap, f)) {
            bm_set(g_bitmap, f);
            g_used_frames++;
            return f * PAGE_SIZE;
        }
    }
    return 0;
}

int pmm_free_frame(uint64_t phys_addr) {
    /* Reject unaligned addresses */
    if ((phys_addr & (PAGE_SIZE - 1)) != 0) {
        return 0;
    }
    uint64_t f = phys_addr / PAGE_SIZE;
    if (f >= g_total_frames) {
        return 0;
    }
    /* Never allow freeing reserved kernel, heap, low memory, or E820 hole frames */
    if (bm_test(g_reserved_bitmap, f)) {
        return 0;
    }
    /* Prevent double-free */
    if (!bm_test(g_bitmap, f)) {
        return 0;
    }
    bm_clear(g_bitmap, f);
    if (g_used_frames > 0) g_used_frames--;
    return 1;
}
