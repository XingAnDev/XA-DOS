#include "xa_memory.h"
#include "limine_min.h"

#define PMM_MAX_PHYS_BYTES (64ULL * 1024ULL * 1024ULL * 1024ULL)
#define PMM_MAX_PAGES (PMM_MAX_PHYS_BYTES / XA_PAGE_SIZE)
#define PMM_BITMAP_BYTES (PMM_MAX_PAGES / 8ULL)
#define PMM_FIRST_PAGE (0x100000ULL / XA_PAGE_SIZE)
#define PMM_MAX_RANGES 128u

struct usable_range { uint64_t first_page; uint64_t page_count; };
static uint8_t page_bitmap[PMM_BITMAP_BYTES];
static struct usable_range usable_ranges[PMM_MAX_RANGES];
static uint32_t usable_range_count;
static uint64_t hhdm_offset;
static uint64_t total_usable_pages;
static uint64_t free_page_count;
static bool initialized;

static bool bit_is_set(uint64_t page) {
    return (page_bitmap[page >> 3] & (uint8_t)(1u << (page & 7u))) != 0;
}

static void bit_set(uint64_t page) {
    page_bitmap[page >> 3] |= (uint8_t)(1u << (page & 7u));
}

static void bit_clear(uint64_t page) {
    page_bitmap[page >> 3] &= (uint8_t)~(1u << (page & 7u));
}

static bool page_is_usable(uint64_t page) {
    if (page < PMM_FIRST_PAGE || page >= PMM_MAX_PAGES) return false;
    for (uint32_t i = 0; i < usable_range_count; ++i) {
        uint64_t first = usable_ranges[i].first_page;
        uint64_t count = usable_ranges[i].page_count;
        if (page >= first && page - first < count) return true;
    }
    return false;
}

void *pmm_phys_to_virt(uint64_t physical_address) {
    if (!initialized || physical_address > UINT64_MAX - hhdm_offset) return NULL;
    return (void *)(uintptr_t)(hhdm_offset + physical_address);
}

bool pmm_range_overlaps_usable(uint64_t physical_address, uint64_t length) {
    if (!initialized || length == 0u || physical_address > UINT64_MAX - length) return true;
    uint64_t end = physical_address + length;
    for (uint32_t i = 0; i < usable_range_count; ++i) {
        uint64_t start = usable_ranges[i].first_page * XA_PAGE_SIZE;
        uint64_t range_end = start + usable_ranges[i].page_count * XA_PAGE_SIZE;
        if (physical_address < range_end && start < end) return true;
    }
    return false;
}

bool memory_init(void *memmap_response_pointer, uint64_t offset) {
    struct limine_memmap_response *response =
        (struct limine_memmap_response *)memmap_response_pointer;
    if (response == NULL || response->entries == NULL || offset == 0) return false;

    for (uint64_t i = 0; i < PMM_BITMAP_BYTES; ++i) page_bitmap[i] = 0xFFu;
    hhdm_offset = offset;
    usable_range_count = 0;
    total_usable_pages = 0;
    free_page_count = 0;

    for (uint64_t i = 0; i < response->entry_count; ++i) {
        struct limine_memmap_entry *entry = response->entries[i];
        if (entry == NULL || entry->type != LIMINE_MEMMAP_USABLE || entry->length == 0) continue;
        if (entry->base > UINT64_MAX - entry->length) continue;

        uint64_t start = entry->base;
        uint64_t end = entry->base + entry->length;
        if (start < 0x100000ULL) start = 0x100000ULL;
        if (start > UINT64_MAX - (XA_PAGE_SIZE - 1u)) continue;
        start = (start + XA_PAGE_SIZE - 1u) & ~(uint64_t)(XA_PAGE_SIZE - 1u);
        end &= ~(uint64_t)(XA_PAGE_SIZE - 1u);
        if (end <= start || start >= PMM_MAX_PHYS_BYTES) continue;
        if (end > PMM_MAX_PHYS_BYTES) end = PMM_MAX_PHYS_BYTES;

        uint64_t first_page = start / XA_PAGE_SIZE;
        uint64_t page_count = (end - start) / XA_PAGE_SIZE;
        if (page_count == 0 || usable_range_count >= PMM_MAX_RANGES) continue;

        usable_ranges[usable_range_count].first_page = first_page;
        usable_ranges[usable_range_count].page_count = page_count;
        usable_range_count++;

        for (uint64_t page = first_page; page < first_page + page_count; ++page) {
            if (bit_is_set(page)) {
                bit_clear(page);
                ++free_page_count;
                ++total_usable_pages;
            }
        }
    }

    if (free_page_count == 0) return false;
    initialized = true;
    return true;
}

uint64_t pmm_alloc_pages(size_t count) {
    if (!initialized || count == 0 || (uint64_t)count > free_page_count ||
        (uint64_t)count > PMM_MAX_PAGES - PMM_FIRST_PAGE) return 0;

    uint64_t run_start = 0;
    size_t run_length = 0;
    for (uint64_t page = PMM_FIRST_PAGE; page < PMM_MAX_PAGES; ++page) {
        if (!bit_is_set(page)) {
            if (run_length == 0) run_start = page;
            ++run_length;
            if (run_length == count) {
                for (uint64_t n = 0; n < (uint64_t)count; ++n) bit_set(run_start + n);
                free_page_count -= (uint64_t)count;
                uint64_t physical = run_start * XA_PAGE_SIZE;
                volatile uint8_t *memory = (volatile uint8_t *)pmm_phys_to_virt(physical);
                if (memory == NULL) {
                    for (uint64_t n = 0; n < (uint64_t)count; ++n) bit_clear(run_start + n);
                    free_page_count += (uint64_t)count;
                    return 0;
                }
                for (uint64_t n = 0; n < (uint64_t)count * XA_PAGE_SIZE; ++n) memory[n] = 0;
                return physical;
            }
        } else {
            run_length = 0;
        }
    }
    return 0;
}

uint64_t pmm_alloc_page(void) {
    return pmm_alloc_pages(1u);
}

bool pmm_free_pages(uint64_t physical_address, size_t count) {
    if (!initialized || count == 0 || (physical_address & (XA_PAGE_SIZE - 1u)) != 0) return false;
    uint64_t first_page = physical_address / XA_PAGE_SIZE;
    if (first_page >= PMM_MAX_PAGES || (uint64_t)count > PMM_MAX_PAGES - first_page) return false;

    for (uint64_t n = 0; n < (uint64_t)count; ++n) {
        uint64_t page = first_page + n;
        if (!page_is_usable(page) || !bit_is_set(page)) return false;
    }
    for (uint64_t n = 0; n < (uint64_t)count; ++n) bit_clear(first_page + n);
    free_page_count += (uint64_t)count;
    return true;
}

bool pmm_free_page(uint64_t physical_address) {
    return pmm_free_pages(physical_address, 1u);
}

void memory_get_stats(xa_memory_stats_t *stats) {
    if (stats == NULL) return;
    stats->total_usable_pages = total_usable_pages;
    stats->free_pages = free_page_count;
    stats->allocated_pages = total_usable_pages - free_page_count;
    stats->hhdm_offset = hhdm_offset;
    stats->max_physical_address = PMM_MAX_PHYS_BYTES;
    heap_get_stats(&stats->heap_allocations, &stats->heap_pages);
}

bool memory_self_test(void) {
    uint64_t first = pmm_alloc_pages(2);
    if (first == 0) return false;
    uint8_t *bytes = (uint8_t *)pmm_phys_to_virt(first);
    if (bytes == NULL) {
        (void)pmm_free_pages(first, 2);
        return false;
    }
    bytes[0] = 0x5Au;
    bytes[XA_PAGE_SIZE] = 0xA5u;
    bool ok = bytes[0] == 0x5Au && bytes[XA_PAGE_SIZE] == 0xA5u;
    bool freed = pmm_free_pages(first, 2);
    if (!ok || !freed) return false;

    uint8_t *heap_test = (uint8_t *)kmalloc(37u);
    if (heap_test == NULL) return false;
    for (unsigned i = 0; i < 37u; ++i) heap_test[i] = (uint8_t)(i ^ 0x5Au);
    bool heap_ok = true;
    for (unsigned i = 0; i < 37u; ++i) {
        if (heap_test[i] != (uint8_t)(i ^ 0x5Au)) heap_ok = false;
    }
    bool heap_freed = kfree(heap_test);
    return heap_ok && heap_freed;
}
