#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "uniter/drivers.h"
#include "uniter/mm.h"

/* Satisfy _kernel_end symbol for linking pmm.c on host */
uint8_t _kernel_end[1];

/* Stub VGA/serial for kstring.c linkage (unused by tested units) */
void vga_putc(char c) { (void)c; }
void serial_putc(char c) { (void)c; }

static void test_heap_alignment(void) {
    static uint8_t backing[4096];
    /* Intentionally pass an unaligned base (+3 bytes) */
    heap_init(backing + 3, sizeof(backing) - 3);

    void *a = kmalloc(1);
    void *b = kmalloc(7);
    void *c = kmalloc(33);
    void *d = kmalloc(128);

    assert(a && ((uintptr_t)a % 16) == 0);
    assert(b && ((uintptr_t)b % 16) == 0);
    assert(c && ((uintptr_t)c % 16) == 0);
    assert(d && ((uintptr_t)d % 16) == 0);

    kfree(b);
    kfree(c);
    void *e = kmalloc(48);
    assert(e && ((uintptr_t)e % 16) == 0);
    kfree(a);
    kfree(d);
    kfree(e);

    assert(heap_used_bytes() == 0);
    printf("[PASS] heap_alignment (unaligned base, split, coalesce, 16-byte aligned)\n");
}

static void test_pmm_safety(void) {
    e820_entry_t map[3] = {
        { 0x00000000ULL, 0x0009FC00ULL, 1, 1 }, /* low memory usable */
        { 0x00100000ULL, 0x00400000ULL, 1, 1 }, /* 1..5 MiB usable */
        { 0x00300000ULL, 0x00010000ULL, 2, 1 }, /* reserved hole inside usable range */
    };
    /* Kernel ends at 0x00120000; heap occupies 0x00200000..0x00240000 */
    pmm_init_from_map(3, map, 0x00120000ULL);

    /* Reserved regions must NOT be freeable */
    assert(pmm_is_frame_reserved(0x00000000ULL) == 1);
    assert(pmm_is_frame_reserved(0x00010000ULL) == 1);
    assert(pmm_is_frame_reserved(0x00100000ULL) == 1);
    assert(pmm_is_frame_reserved(0x00200000ULL) == 1);
    assert(pmm_is_frame_reserved(0x00300000ULL) == 1);

    uint64_t used_before = pmm_used_frames();
    assert(pmm_free_frame(0x00000000ULL) == 0); /* low 1 MiB */
    assert(pmm_free_frame(0x00010000ULL) == 0); /* kernel start */
    assert(pmm_free_frame(0x00100000ULL) == 0); /* inside kernel_end */
    assert(pmm_free_frame(0x00200000ULL) == 0); /* inside heap */
    assert(pmm_free_frame(0x00300000ULL) == 0); /* E820 reserved hole */
    assert(pmm_free_frame(0x00120001ULL) == 0); /* unaligned */
    assert(pmm_used_frames() == used_before);

    /* Genuine usable frame allocation and free */
    uint64_t f1 = pmm_alloc_frame();
    assert(f1 != 0 && (f1 % PAGE_SIZE) == 0);
    assert(pmm_is_frame_reserved(f1) == 0);
    assert(pmm_used_frames() == used_before + 1);

    /* Free once succeeds; double-free fails cleanly */
    assert(pmm_free_frame(f1) == 1);
    assert(pmm_used_frames() == used_before);
    assert(pmm_free_frame(f1) == 0);
    assert(pmm_used_frames() == used_before);

    printf("[PASS] pmm_safety (reserved protection, unaligned reject, double-free reject)\n");
}

static void test_pci_guard(void) {
    pci_device_t dummy;
    assert(pci_scan(NULL, 16) == 0);
    assert(pci_scan(&dummy, 0) == 0);
    printf("[PASS] pci_guard (NULL out and zero capacity)\n");
}

static void test_rtc_conversion(void) {
    assert(rtc_convert_hour_12_to_24(12, 0) == 0);   /* 12 AM -> 00 */
    assert(rtc_convert_hour_12_to_24(1,  0) == 1);   /*  1 AM -> 01 */
    assert(rtc_convert_hour_12_to_24(11, 0) == 11);  /* 11 AM -> 11 */
    assert(rtc_convert_hour_12_to_24(12, 1) == 12);  /* 12 PM -> 12 */
    assert(rtc_convert_hour_12_to_24(1,  1) == 13);  /*  1 PM -> 13 */
    assert(rtc_convert_hour_12_to_24(11, 1) == 23);  /* 11 PM -> 23 */
    printf("[PASS] rtc_12_to_24 (12 AM -> 0, 12 PM -> 12, full 24h coverage)\n");
}

int main(void) {
    test_heap_alignment();
    test_pmm_safety();
    test_pci_guard();
    test_rtc_conversion();
    printf("ALL HOST UNIT TESTS PASSED\n");
    return 0;
}
