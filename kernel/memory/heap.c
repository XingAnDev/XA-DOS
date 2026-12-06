#include "xa_memory.h"
#include "xa.h"

#define HEAP_MAGIC 0x5841484541503036ULL
#define HEAP_GUARD 0xA6D19C5273E84B0FULL

typedef struct {
    uint64_t magic;
    uint64_t page_count;
    uint64_t requested_size;
    uint64_t guard;
} heap_header_t;

static uint64_t active_allocations;
static uint64_t active_pages;

void *kmalloc(size_t size) {
    if (size == 0 || size > (uint64_t)SIZE_MAX - sizeof(heap_header_t)) return NULL;
    uint64_t total = (uint64_t)size + sizeof(heap_header_t);
    uint64_t pages = (total + XA_PAGE_SIZE - 1u) / XA_PAGE_SIZE;
    if (pages == 0 || pages > (uint64_t)SIZE_MAX) return NULL;
    uint64_t physical = pmm_alloc_pages((size_t)pages);
    if (physical == 0) return NULL;

    heap_header_t *header = (heap_header_t *)pmm_phys_to_virt(physical);
    if (header == NULL) {
        (void)pmm_free_pages(physical, (size_t)pages);
        return NULL;
    }
    header->magic = HEAP_MAGIC;
    header->page_count = pages;
    header->requested_size = size;
    header->guard = HEAP_GUARD ^ physical ^ size ^ pages;
    ++active_allocations;
    active_pages += pages;
    return (void *)(header + 1);
}

bool kfree(void *pointer) {
    if (pointer == NULL) return true;
    heap_header_t *header = ((heap_header_t *)pointer) - 1;
    uint64_t physical = 0;
    uint64_t pages = header->page_count;
    uint64_t size = header->requested_size;
    if (header->magic != HEAP_MAGIC || pages == 0) return false;

    /* The header address is in the HHDM; recover its physical offset. */
    xa_memory_stats_t stats;
    memory_get_stats(&stats);
    uintptr_t address = (uintptr_t)header;
    if ((uint64_t)address < stats.hhdm_offset) return false;
    physical = (uint64_t)address - stats.hhdm_offset;
    if (header->guard != (HEAP_GUARD ^ physical ^ size ^ pages)) return false;

    if (!pmm_free_pages(physical, (size_t)pages)) return false;
    if (active_allocations > 0) --active_allocations;
    if (active_pages >= pages) active_pages -= pages;
    return true;
}

void heap_get_stats(uint64_t *allocations, uint64_t *pages) {
    if (allocations != NULL) *allocations = active_allocations;
    if (pages != NULL) *pages = active_pages;
}

void memory_print_heap(void) {
    uint64_t allocations = 0, pages = 0;
    heap_get_stats(&allocations, &pages);
    terminal_write("KERNEL HEAP\n");
    terminal_write("-----------\n");
    terminal_write("ACTIVE ALLOCATIONS: ");
    terminal_write_u64(allocations);
    terminal_newline();
    terminal_write("ALLOCATED PAGES:    ");
    terminal_write_u64(pages);
    terminal_write(" (");
    terminal_write_u64(pages * XA_PAGE_SIZE);
    terminal_write(" BYTES)\n");
}
