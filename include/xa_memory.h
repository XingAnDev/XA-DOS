#ifndef XA_MEMORY_H
#define XA_MEMORY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XA_PAGE_SIZE 4096u
#define XA_VM_WRITE  0x01u
#define XA_VM_USER   0x02u
#define XA_VM_UNCACHED 0x04u /* x86 PCD|PWT: uncached MMIO mapping */

typedef struct {
    uint64_t total_usable_pages;
    uint64_t free_pages;
    uint64_t allocated_pages;
    uint64_t hhdm_offset;
    uint64_t max_physical_address;
    uint64_t heap_allocations;
    uint64_t heap_pages;
} xa_memory_stats_t;

bool memory_init(void *memmap_response, uint64_t hhdm_offset);
void memory_get_stats(xa_memory_stats_t *stats);
void memory_print_summary(void);
void memory_print_heap(void);

uint64_t pmm_alloc_pages(size_t count);
uint64_t pmm_alloc_page(void);
bool pmm_free_pages(uint64_t physical_address, size_t count);
bool pmm_free_page(uint64_t physical_address);
void *pmm_phys_to_virt(uint64_t physical_address);
bool pmm_range_overlaps_usable(uint64_t physical_address, uint64_t length);

void *kmalloc(size_t size);
bool kfree(void *pointer);

bool vm_map_page(uint64_t virtual_address, uint64_t physical_address, uint64_t flags);
bool vm_unmap_page(uint64_t virtual_address, uint64_t *physical_address_out);
bool vm_map_mmio_range(uint64_t virtual_base, uint64_t physical_base, size_t length);
bool vm_unmap_mmio_range(uint64_t virtual_base, size_t length);
bool vm_translate(uint64_t virtual_address, uint64_t *physical_address_out);
void vm_print_summary(void);
bool vm_self_test(void);
bool memory_self_test(void);
void heap_get_stats(uint64_t *allocations, uint64_t *pages);

#endif
