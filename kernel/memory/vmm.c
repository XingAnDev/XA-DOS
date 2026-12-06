#include "xa_memory.h"
#include "xa.h"

#define PTE_PRESENT 0x001ULL
#define PTE_WRITABLE 0x002ULL
#define PTE_USER 0x004ULL
#define PTE_WRITE_THROUGH 0x008ULL
#define PTE_CACHE_DISABLE 0x010ULL
#define PTE_HUGE 0x080ULL
#define PTE_ADDRESS 0x000FFFFFFFFFF000ULL

static uint64_t read_cr3(void) {
    uint64_t value;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(value));
    return value & PTE_ADDRESS;
}

static void invalidate_page(uint64_t address) {
    __asm__ volatile ("invlpg (%0)" : : "r"((void *)(uintptr_t)address) : "memory");
}

static uint64_t *table_from_entry(uint64_t entry) {
    return (uint64_t *)pmm_phys_to_virt(entry & PTE_ADDRESS);
}

static uint64_t *walk_to_pte(uint64_t virtual_address, bool create, bool user) {
    uint64_t canonical_top = virtual_address >> 47;
    if (canonical_top != 0 && canonical_top != 0x1FFFFu) return NULL;

    uint64_t *table = (uint64_t *)pmm_phys_to_virt(read_cr3());
    if (table == NULL) return NULL;
    const uint16_t indices[4] = {
        (uint16_t)((virtual_address >> 39) & 0x1FFu),
        (uint16_t)((virtual_address >> 30) & 0x1FFu),
        (uint16_t)((virtual_address >> 21) & 0x1FFu),
        (uint16_t)((virtual_address >> 12) & 0x1FFu)
    };

    for (unsigned level = 0; level < 3; ++level) {
        uint64_t entry = table[indices[level]];
        if ((entry & PTE_PRESENT) == 0) {
            if (!create) return NULL;
            uint64_t new_table_phys = pmm_alloc_page();
            if (new_table_phys == 0) return NULL;
            uint64_t flags = PTE_PRESENT | PTE_WRITABLE | (user ? PTE_USER : 0);
            table[indices[level]] = (new_table_phys & PTE_ADDRESS) | flags;
            entry = table[indices[level]];
        } else {
            if ((entry & PTE_HUGE) != 0) return NULL;
            if (create) {
                if (user && (entry & PTE_USER) == 0) table[indices[level]] = entry | PTE_USER;
                if ((entry & PTE_WRITABLE) == 0) table[indices[level]] = table[indices[level]] | PTE_WRITABLE;
            }
            entry = table[indices[level]];
        }
        table = table_from_entry(entry);
        if (table == NULL) return NULL;
    }
    return &table[indices[3]];
}

bool vm_map_page(uint64_t virtual_address, uint64_t physical_address, uint64_t flags) {
    if ((virtual_address & (XA_PAGE_SIZE - 1u)) != 0 ||
        (physical_address & (XA_PAGE_SIZE - 1u)) != 0 ||
        (physical_address & ~PTE_ADDRESS) != 0) return false;
    bool user = (flags & XA_VM_USER) != 0;
    uint64_t *pte = walk_to_pte(virtual_address, true, user);
    if (pte == NULL || (*pte & PTE_PRESENT) != 0) return false;
    uint64_t entry_flags = PTE_PRESENT;
    if ((flags & XA_VM_WRITE) != 0) entry_flags |= PTE_WRITABLE;
    if (user) entry_flags |= PTE_USER;
    if ((flags & XA_VM_UNCACHED) != 0u) entry_flags |= PTE_WRITE_THROUGH | PTE_CACHE_DISABLE;
    *pte = physical_address | entry_flags;
    invalidate_page(virtual_address);
    return true;
}

bool vm_map_mmio_range(uint64_t virtual_base, uint64_t physical_base, size_t length) {
    if (length == 0u || (virtual_base & (XA_PAGE_SIZE - 1u)) != 0u ||
        (physical_base & (XA_PAGE_SIZE - 1u)) != 0u ||
        length > 1024u * 1024u || physical_base > UINT64_MAX - length) return false;
    uint64_t rounded = ((uint64_t)length + XA_PAGE_SIZE - 1u) & ~(uint64_t)(XA_PAGE_SIZE - 1u);
    if (virtual_base > UINT64_MAX - rounded) return false;
    size_t mapped = 0u;
    for (uint64_t offset = 0u; offset < rounded; offset += XA_PAGE_SIZE) {
        if (!vm_map_page(virtual_base + offset, physical_base + offset,
                         XA_VM_WRITE | XA_VM_UNCACHED)) {
            for (size_t rollback = 0u; rollback < mapped; rollback += XA_PAGE_SIZE)
                (void)vm_unmap_page(virtual_base + rollback, NULL);
            return false;
        }
        mapped += XA_PAGE_SIZE;
    }
    __asm__ volatile ("mfence" ::: "memory");
    return true;
}

bool vm_unmap_mmio_range(uint64_t virtual_base, size_t length) {
    if (length == 0u || (virtual_base & (XA_PAGE_SIZE - 1u)) != 0u ||
        length > 1024u * 1024u) return false;
    uint64_t rounded = ((uint64_t)length + XA_PAGE_SIZE - 1u) & ~(uint64_t)(XA_PAGE_SIZE - 1u);
    if (virtual_base > UINT64_MAX - rounded) return false;
    bool ok = true;
    for (uint64_t offset = 0u; offset < rounded; offset += XA_PAGE_SIZE) {
        if (!vm_unmap_page(virtual_base + offset, NULL)) ok = false;
    }
    __asm__ volatile ("mfence" ::: "memory");
    return ok;
}

bool vm_unmap_page(uint64_t virtual_address, uint64_t *physical_address_out) {
    if ((virtual_address & (XA_PAGE_SIZE - 1u)) != 0) return false;
    uint64_t *pte = walk_to_pte(virtual_address, false, false);
    if (pte == NULL || (*pte & PTE_PRESENT) == 0) return false;
    if (physical_address_out != NULL) *physical_address_out = *pte & PTE_ADDRESS;
    *pte = 0;
    invalidate_page(virtual_address);
    return true;
}

bool vm_translate(uint64_t virtual_address, uint64_t *physical_address_out) {
    if (physical_address_out == NULL) return false;
    uint64_t *pte = walk_to_pte(virtual_address, false, false);
    if (pte == NULL || (*pte & PTE_PRESENT) == 0) return false;
    *physical_address_out = (*pte & PTE_ADDRESS) | (virtual_address & (XA_PAGE_SIZE - 1u));
    return true;
}

void vm_print_summary(void) {
    terminal_write("VIRTUAL MEMORY\n");
    terminal_write("--------------\n");
    terminal_write("CURRENT CR3: 0x");
    uint64_t cr3 = read_cr3();
    char digits[17];
    static const char hex[] = "0123456789ABCDEF";
    for (unsigned i = 0; i < 16; ++i) digits[i] = hex[(cr3 >> ((15u - i) * 4u)) & 0xFu];
    digits[16] = '\0';
    terminal_write(digits);
    terminal_newline();
    terminal_write("PAGE SIZE: 4096 BYTES\n");
    terminal_write("MODE: CURRENT KERNEL ADDRESS SPACE\n");
    terminal_write("NOTE: SEPARATE USER ADDRESS SPACES ARE NOT ENABLED.\n");
}


bool vm_self_test(void) {
    const uint64_t test_virtual = 0x0000400000000000ULL;
    uint64_t physical = pmm_alloc_page();
    if (physical == 0) return false;
    bool mapped = vm_map_page(test_virtual, physical, XA_VM_WRITE);
    uint64_t translated = 0;
    bool translated_ok = mapped && vm_translate(test_virtual + 0x123u, &translated) &&
                         translated == physical + 0x123u;
    uint64_t unmapped_physical = 0;
    bool unmapped = mapped && vm_unmap_page(test_virtual, &unmapped_physical) &&
                    unmapped_physical == physical;
    /* Never return a frame to PMM while a live PTE may still reference it. */
    bool freed = (!mapped || unmapped) && pmm_free_page(physical);
    return mapped && translated_ok && unmapped && freed;
}
