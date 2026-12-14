#ifndef HEAP_H
#define HEAP_H

#include <stdint.h>
#include <stddef.h>

#define HEAP_START_VIRT 0xFFFFB00000000000ULL
#define HEAP_INITIAL_SIZE (32 * 1024 * 1024) /* 8 MB initial heap */
#define HEAP_MIN_BLOCK 16

struct heap_segment_header {
    size_t length;                      /* Data length (excluding header) */
    int is_free;                        /* 1 if free, 0 if allocated */
    struct heap_segment_header *next;   /* Next segment */
    struct heap_segment_header *prev;   /* Previous segment */
};

struct VirtualMemoryManager;

void heap_init(struct VirtualMemoryManager *vmm);
void *kmalloc(size_t size);
void *kcalloc(size_t num, size_t size);
void *krealloc(void *ptr, size_t new_size);
void kfree(void *ptr);

#endif
