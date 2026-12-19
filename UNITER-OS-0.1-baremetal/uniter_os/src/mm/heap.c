#include "uniter/mm.h"

#define HEAP_ALIGN 16UL

/* Aligned to 16 bytes so sizeof(heap_block_t) == 32 on x86_64,
 * guaranteeing every payload pointer (b + 1) is 16-byte aligned. */
typedef struct heap_block {
    size_t size;              /* payload bytes (always a multiple of 16) */
    int free;
    struct heap_block *next;
} __attribute__((aligned(HEAP_ALIGN))) heap_block_t;

_Static_assert((sizeof(heap_block_t) % HEAP_ALIGN) == 0,
               "heap_block_t size must be a multiple of 16 bytes");

static heap_block_t *g_head = 0;
static size_t g_total = 0;

void heap_init(void *base, size_t size) {
    if (!base) return;
    uintptr_t raw = (uintptr_t)base;
    uintptr_t aligned = (raw + (HEAP_ALIGN - 1)) & ~(HEAP_ALIGN - 1);
    size_t offset = (size_t)(aligned - raw);
    if (size <= offset + sizeof(heap_block_t) + HEAP_ALIGN) {
        g_head = 0;
        g_total = 0;
        return;
    }

    size_t usable = (size - offset) & ~(HEAP_ALIGN - 1);
    g_head = (heap_block_t *)aligned;
    g_head->size = usable - sizeof(heap_block_t);
    g_head->free = 1;
    g_head->next = 0;
    g_total = usable;
}

void *kmalloc(size_t size) {
    if (!g_head || size == 0) return 0;
    size = (size + (HEAP_ALIGN - 1)) & ~(HEAP_ALIGN - 1);

    for (heap_block_t *b = g_head; b; b = b->next) {
        if (!b->free || b->size < size) continue;
        if (b->size >= size + sizeof(heap_block_t) + HEAP_ALIGN) {
            heap_block_t *split = (heap_block_t *)((uint8_t *)(b + 1) + size);
            split->size = b->size - size - sizeof(heap_block_t);
            split->free = 1;
            split->next = b->next;
            b->size = size;
            b->next = split;
        }
        b->free = 0;
        return (void *)(b + 1);
    }
    return 0;
}

void kfree(void *ptr) {
    if (!ptr) return;
    heap_block_t *b = ((heap_block_t *)ptr) - 1;
    b->free = 1;

    /* Coalesce adjacent free blocks */
    for (heap_block_t *cur = g_head; cur && cur->next; ) {
        if (cur->free && cur->next->free) {
            cur->size += sizeof(heap_block_t) + cur->next->size;
            cur->next = cur->next->next;
        } else {
            cur = cur->next;
        }
    }
}

size_t heap_total_bytes(void) {
    return g_total;
}

size_t heap_used_bytes(void) {
    size_t used = 0;
    for (heap_block_t *b = g_head; b; b = b->next) {
        if (!b->free) used += b->size + sizeof(heap_block_t);
    }
    return used;
}

size_t heap_free_bytes(void) {
    size_t used = heap_used_bytes();
    return g_total > used ? (g_total - used) : 0;
}
