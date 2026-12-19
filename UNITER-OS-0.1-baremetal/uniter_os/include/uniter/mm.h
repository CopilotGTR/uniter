#ifndef UNITER_MM_H
#define UNITER_MM_H

#include <stddef.h>
#include <stdint.h>

#define PAGE_SIZE 4096ULL

typedef struct {
    uint64_t base;
    uint64_t length;
    uint32_t type;
    uint32_t acpi_attr;
} __attribute__((packed)) e820_entry_t;

void pmm_init(void);
void pmm_init_from_map(uint32_t count, const e820_entry_t *entries, uint64_t kernel_end_addr);
uint64_t pmm_total_bytes(void);
uint64_t pmm_usable_bytes(void);
uint64_t pmm_total_frames(void);
uint64_t pmm_used_frames(void);
uint64_t pmm_free_frames(void);
int pmm_is_frame_reserved(uint64_t phys_addr);
uint64_t pmm_alloc_frame(void);
int pmm_free_frame(uint64_t phys_addr);
uint32_t pmm_e820_count(void);
const e820_entry_t *pmm_e820_entries(void);

void heap_init(void *base, size_t size);
void *kmalloc(size_t size);
void kfree(void *ptr);
size_t heap_total_bytes(void);
size_t heap_used_bytes(void);
size_t heap_free_bytes(void);

#endif
