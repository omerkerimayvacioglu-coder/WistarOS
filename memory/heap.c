#include "../include/heap.h"
#include "vmm.h"
#include "memory.h"
#include "hhdm.h"
#include "../include/debug.h"
#include "../include/string.h"

#ifndef SIZE_MAX
#define SIZE_MAX ((size_t)-1)
#endif

static struct VirtualMemoryManager *global_vmm = 0;
static struct heap_segment_header *heap_first = 0;
static uintptr_t heap_end_virt = HEAP_START_VIRT;

static inline size_t align16(size_t size)
{
    return (size + 15) & ~(size_t)15;
}

static void combine_free_segments(struct heap_segment_header *segment)
{
    if (!segment) return;

    /* Merge with next segment if it is free */
    if (segment->next && segment->next->is_free) {
        segment->length += sizeof(struct heap_segment_header) + segment->next->length;
        segment->next = segment->next->next;
        if (segment->next) {
            segment->next->prev = segment;
        }
    }

    /* Merge with prev segment if it is free */
    if (segment->prev && segment->prev->is_free) {
        segment->prev->length += sizeof(struct heap_segment_header) + segment->length;
        segment->prev->next = segment->next;
        if (segment->next) {
            segment->next->prev = segment->prev;
        }
    }
}
static int expand_heap(size_t bytes)
{
    if (!global_vmm || bytes == 0) return 0;

    size_t page_count = (bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    uintptr_t old_heap_end = heap_end_virt;
    size_t allocated_pages = 0;

    for (size_t i = 0; i < page_count; i++) {
        uintptr_t phys = (uintptr_t)AllocPage();
        if (!phys) {
            debug_write("heap: ERROR - AllocPage failed during heap expansion at page index ");
            debug_write_hex64(i);
            debug_write("/");
            debug_write_hex64(page_count);
            debug_write("\n");
            break;
        }

        /* vmm_map void dondugu icin dogrudan cagiriyoruz */
        vmm_map(global_vmm, heap_end_virt, phys, PAGE_WRITE | PAGE_PRESENT);

        heap_end_virt += PAGE_SIZE;
        allocated_pages++;
    }

    if (allocated_pages == 0) {
        debug_write("heap: ERROR - Could not allocate any pages for expansion!\n");
        return 0;
    }

    /* Istenen sayfa sayisindan az ayrildigini tespit etmek icin log */
    if (allocated_pages < page_count) {
        debug_write("heap: WARNING - Partial allocation! Allocated ");
        debug_write_hex64(allocated_pages);
        debug_write(" / ");
        debug_write_hex64(page_count);
        debug_write(" pages.\n");
    }

    /* Construct a new free header for the newly mapped memory */
    struct heap_segment_header *new_segment = (struct heap_segment_header *)old_heap_end;
    new_segment->length = (allocated_pages * PAGE_SIZE) - sizeof(struct heap_segment_header);
    new_segment->is_free = 1;
    new_segment->next = 0;
    new_segment->prev = 0;

    if (!heap_first) {
        heap_first = new_segment;
    } else {
        /* Append to the end of the segment linked list */
        struct heap_segment_header *last = heap_first;
        while (last->next) {
            last = last->next;
        }
        last->next = new_segment;
        new_segment->prev = last;

        /* Coalesce with preceding block if free */
        combine_free_segments(new_segment);
    }

    return (allocated_pages == page_count) ? 1 : 0;
}

void heap_init(struct VirtualMemoryManager *vmm)
{
    debug_write("heap: initializing kernel heap at 0x");
    debug_write_hex64(HEAP_START_VIRT);
    debug_write("\n");

    global_vmm = vmm;
    heap_end_virt = HEAP_START_VIRT;
    heap_first = 0;

    if (!expand_heap(HEAP_INITIAL_SIZE)) {
        debug_write("heap: failed to initialize initial heap!\n");
        return;
    }

    debug_write("heap: kernel heap initialized successfully. Free size: 0x");
    debug_write_hex64(heap_first->length);
    debug_write(" bytes\n");
}

void *kmalloc(size_t size)
{
    if (size == 0 || !heap_first) {
        return 0;
    }

    size_t alloc_size = align16(size);
    struct heap_segment_header *current = heap_first;

    while (current) {
        if (current->is_free && current->length >= alloc_size) {
            /* Check if we can split this segment */
            if (current->length >= alloc_size + sizeof(struct heap_segment_header) + HEAP_MIN_BLOCK) {
                struct heap_segment_header *new_segment = (struct heap_segment_header *)
                    ((uintptr_t)current + sizeof(struct heap_segment_header) + alloc_size);

                new_segment->length = current->length - alloc_size - sizeof(struct heap_segment_header);
                new_segment->is_free = 1;
                new_segment->next = current->next;
                new_segment->prev = current;

                if (current->next) {
                    current->next->prev = new_segment;
                }
                current->next = new_segment;
                current->length = alloc_size;
            }

            current->is_free = 0;
            return (void *)((uintptr_t)current + sizeof(struct heap_segment_header));
        }

        current = current->next;
    }

    /* If no segment found, expand heap */
    size_t needed_bytes = alloc_size + sizeof(struct heap_segment_header);
    if (!expand_heap(needed_bytes > HEAP_INITIAL_SIZE ? needed_bytes : HEAP_INITIAL_SIZE)) {
        debug_write("heap: out of memory in kmalloc!\n");
        return 0;
    }

    /* Retry allocation */
    return kmalloc(size);
}

void kfree(void *ptr)
{
    if (!ptr) return;

    struct heap_segment_header *segment = (struct heap_segment_header *)
        ((uintptr_t)ptr - sizeof(struct heap_segment_header));

    if (segment->is_free) {
        debug_write("heap: double free detected!\n");
        return;
    }

    segment->is_free = 1;
    combine_free_segments(segment);
}

void *kcalloc(size_t num, size_t size)
{
    if (num != 0 && size > SIZE_MAX / num) {
        debug_write("heap: integer overflow in kcalloc!\n");
        return 0;
    }

    size_t total = num * size;
    void *ptr = kmalloc(total);
    if (ptr) {
        memset(ptr, 0, total);
    }
    return ptr;
}

void *krealloc(void *ptr, size_t new_size)
{
    if (!ptr) return kmalloc(new_size);
    if (new_size == 0) {
        kfree(ptr);
        return 0;
    }

    struct heap_segment_header *segment = (struct heap_segment_header *)
        ((uintptr_t)ptr - sizeof(struct heap_segment_header));

    if (segment->length >= new_size) {
        return ptr;
    }

    void *new_ptr = kmalloc(new_size);
    if (new_ptr) {
        memcpy(new_ptr, ptr, segment->length);
        kfree(ptr);
    }
    return new_ptr;
}