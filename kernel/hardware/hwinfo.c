#include "xa.h"
#include "xa_hwinfo.h"
#include "xa_memory.h"
#include "xa_pci.h"

#define HWINFO_PAGE_COUNT 4u
#define HWINFO_BRAND_SIZE 49u

struct cpuid_regs {
    uint32_t eax;
    uint32_t ebx;
    uint32_t ecx;
    uint32_t edx;
};

struct cpu_snapshot {
    char vendor[13];
    char brand[HWINFO_BRAND_SIZE];
    uint32_t max_basic_leaf;
    uint32_t max_extended_leaf;
    uint32_t family;
    uint32_t model;
    uint32_t stepping;
    bool leaf1_valid;
    bool sse;
    bool sse2;
    bool sse3;
    bool ssse3;
    bool sse41;
    bool sse42;
    bool avx;
    bool xsave;
    bool osxsave;
    bool hypervisor;
};

struct hwinfo_snapshot {
    struct cpu_snapshot cpu;
    xa_memory_stats_t memory;
    xa_pci_scan_stats_t pci;
    bool pci_scan_ok;
};

static uint64_t display_width;
static uint64_t display_height;
static uint64_t display_pitch;
static uint64_t display_count;
static uint64_t memmap_count;
static uint16_t display_bpp;

static void cpuid_query(uint32_t leaf, uint32_t subleaf, struct cpuid_regs *out) {
    __asm__ volatile ("cpuid"
        : "=a" (out->eax), "=b" (out->ebx),
          "=c" (out->ecx), "=d" (out->edx)
        : "a" (leaf), "c" (subleaf));
}

static void store_u32_le(char *destination, uint32_t value) {
    destination[0] = (char)(value & 0xFFu);
    destination[1] = (char)((value >> 8) & 0xFFu);
    destination[2] = (char)((value >> 16) & 0xFFu);
    destination[3] = (char)((value >> 24) & 0xFFu);
}

static void cpu_collect(struct cpu_snapshot *cpu) {
    struct cpuid_regs regs;
    for (size_t i = 0; i < sizeof(*cpu); ++i) {
        ((uint8_t *)cpu)[i] = 0;
    }

    cpuid_query(0, 0, &regs);
    cpu->max_basic_leaf = regs.eax;
    store_u32_le(&cpu->vendor[0], regs.ebx);
    store_u32_le(&cpu->vendor[4], regs.edx);
    store_u32_le(&cpu->vendor[8], regs.ecx);
    cpu->vendor[12] = '\0';

    cpuid_query(0x80000000u, 0, &regs);
    cpu->max_extended_leaf = regs.eax;

    if (cpu->max_extended_leaf >= 0x80000004u) {
        char *brand = cpu->brand;
        for (uint32_t leaf = 0; leaf < 3u; ++leaf) {
            cpuid_query(0x80000002u + leaf, 0, &regs);
            store_u32_le(brand + leaf * 16u + 0u, regs.eax);
            store_u32_le(brand + leaf * 16u + 4u, regs.ebx);
            store_u32_le(brand + leaf * 16u + 8u, regs.ecx);
            store_u32_le(brand + leaf * 16u + 12u, regs.edx);
        }
        cpu->brand[48] = '\0';
        for (size_t i = 0; i < 48u; ++i) {
            unsigned char ch = (unsigned char)cpu->brand[i];
            if (ch < 32u || ch > 126u) cpu->brand[i] = '?';
        }
        size_t end = 48u;
        while (end > 0 && cpu->brand[end - 1u] == ' ') {
            cpu->brand[--end] = '\0';
        }
        size_t start = 0;
        while (cpu->brand[start] == ' ' && start < end) ++start;
        if (start > 0) {
            size_t out = 0;
            while (start < end) cpu->brand[out++] = cpu->brand[start++];
            cpu->brand[out] = '\0';
        }
    } else {
        const char fallback[] = "NOT PROVIDED BY CPUID";
        for (size_t i = 0; i < sizeof(fallback); ++i) cpu->brand[i] = fallback[i];
    }

    if (cpu->max_basic_leaf < 1u) return;
    cpuid_query(1, 0, &regs);
    cpu->leaf1_valid = true;

    uint32_t base_family = (regs.eax >> 8) & 0x0Fu;
    uint32_t base_model = (regs.eax >> 4) & 0x0Fu;
    uint32_t extended_family = (regs.eax >> 20) & 0xFFu;
    uint32_t extended_model = (regs.eax >> 16) & 0x0Fu;
    cpu->family = base_family;
    if (base_family == 0x0Fu) cpu->family += extended_family;
    cpu->model = base_model;
    if (base_family == 0x06u || base_family == 0x0Fu) {
        cpu->model |= extended_model << 4;
    }
    cpu->stepping = regs.eax & 0x0Fu;

    cpu->sse = (regs.edx & (1u << 25)) != 0;
    cpu->sse2 = (regs.edx & (1u << 26)) != 0;
    cpu->sse3 = (regs.ecx & (1u << 0)) != 0;
    cpu->ssse3 = (regs.ecx & (1u << 9)) != 0;
    cpu->sse41 = (regs.ecx & (1u << 19)) != 0;
    cpu->sse42 = (regs.ecx & (1u << 20)) != 0;
    cpu->avx = (regs.ecx & (1u << 28)) != 0;
    cpu->xsave = (regs.ecx & (1u << 26)) != 0;
    cpu->osxsave = (regs.ecx & (1u << 27)) != 0;
    cpu->hypervisor = (regs.ecx & (1u << 31)) != 0;
}

void hwinfo_init(uint64_t framebuffer_width, uint64_t framebuffer_height,
                 uint64_t framebuffer_pitch, uint16_t framebuffer_bpp,
                 uint64_t framebuffer_count, uint64_t memmap_entry_count) {
    display_width = framebuffer_width;
    display_height = framebuffer_height;
    display_pitch = framebuffer_pitch;
    display_bpp = framebuffer_bpp;
    display_count = framebuffer_count;
    memmap_count = memmap_entry_count;
}

static void write_limited(const char *text, uint32_t limit) {
    if (text == NULL) return;
    uint32_t count = 0;
    while (*text != '\0' && count < limit) {
        terminal_putc(*text++);
        ++count;
    }
    if (*text != '\0' && limit >= 3u) terminal_write("...");
}

static uint32_t value_width_for_label(const char *label) {
    uint32_t columns = terminal_get_columns();
    uint32_t label_length = 0;
    while (label[label_length] != '\0') ++label_length;
    if (columns <= label_length + 5u) return 12u;
    return columns - label_length - 5u;
}

static void write_label_text(const char *label, const char *value) {
    terminal_write(label);
    write_limited(value, value_width_for_label(label));
    terminal_newline();
}

static void write_label_number(const char *label, uint64_t value) {
    terminal_write(label);
    terminal_write_u64(value);
    terminal_newline();
}

static void write_mib(const char *label, uint64_t pages) {
    terminal_write(label);
    terminal_write_u64((pages * (uint64_t)XA_PAGE_SIZE) / (1024u * 1024u));
    terminal_write(" MiB\n");
}

static void render_header(uint32_t page) {
    terminal_clear();
    terminal_write("XA-DOS HARDWARE REPORT\n");
    terminal_write("PASSIVE MODE - NO DEVICE ACTIVATION\n");
    terminal_write("PAGE ");
    terminal_write_u64((uint64_t)page + 1u);
    terminal_write(" / ");
    terminal_write_u64(HWINFO_PAGE_COUNT);
    terminal_newline();
    terminal_newline();
}

static void render_page_1(const struct hwinfo_snapshot *snapshot) {
    const struct cpu_snapshot *cpu = &snapshot->cpu;
    terminal_write("SYSTEM OVERVIEW\n");
    terminal_write("ARCHITECTURE : X86-64\n");
    write_label_text("CPU VENDOR  : ", cpu->vendor);
    write_label_text("CPU MODEL   : ", cpu->brand);
    if (cpu->leaf1_valid) {
        terminal_write("CPU FAMILY  : ");
        terminal_write_u64(cpu->family);
        terminal_newline();
        terminal_write("CPU MODEL ID: ");
        terminal_write_u64(cpu->model);
        terminal_newline();
    } else {
        terminal_write("CPU DETAILS : CPUID LEAF 1 UNAVAILABLE\n");
    }
    terminal_write("FIRMWARE    : NOT QUERIED\n");
    terminal_write("MOTHERBOARD : NOT QUERIED\n");
}

static void render_page_2(const struct cpu_snapshot *cpu) {
    terminal_write("PROCESSOR CAPABILITIES\n");
    if (cpu->leaf1_valid) {
        terminal_write("FAMILY / MODEL: ");
        terminal_write_u64(cpu->family);
        terminal_write(" / ");
        terminal_write_u64(cpu->model);
        terminal_newline();
        terminal_write("STEPPING      : ");
        terminal_write_u64(cpu->stepping);
        terminal_newline();
    } else {
        terminal_write("CPUID LEAF 1  : UNAVAILABLE\n");
    }
    terminal_write("FEATURE FLAGS (CPUID)\n");
    terminal_write("SSE / SSE2    : ");
    terminal_write(cpu->sse ? "YES / " : "NO / ");
    terminal_write(cpu->sse2 ? "YES\n" : "NO\n");
    terminal_write("SSE3 / SSSE3  : ");
    terminal_write(cpu->sse3 ? "YES / " : "NO / ");
    terminal_write(cpu->ssse3 ? "YES\n" : "NO\n");
    terminal_write("SSE4.1 / 4.2  : ");
    terminal_write(cpu->sse41 ? "YES / " : "NO / ");
    terminal_write(cpu->sse42 ? "YES\n" : "NO\n");
    terminal_write("AVX CPU FLAG  : "); terminal_write(cpu->avx ? "YES\n" : "NO\n");
    terminal_write("XSAVE CPU FLAG: "); terminal_write(cpu->xsave ? "YES\n" : "NO\n");
    terminal_write("OSXSAVE FLAG  : "); terminal_write(cpu->osxsave ? "YES\n" : "NO\n");
    if (cpu->avx) terminal_write("OS AVX STATE  : NOT VERIFIED\n");
    terminal_write("HYPERVISOR    : "); terminal_write(cpu->hypervisor ? "DETECTED\n" : "NOT DETECTED\n");
}

static void render_page_3(const struct hwinfo_snapshot *snapshot) {
    terminal_write("MEMORY INFORMATION\n");
    terminal_write("SOURCE: LIMINE USABLE MAP\n");
    write_mib("USABLE MANAGED: ", snapshot->memory.total_usable_pages);
    write_mib("FREE MANAGED  : ", snapshot->memory.free_pages);
    write_label_number("FREE PAGES    : ", snapshot->memory.free_pages);
    write_label_number("ALLOC PAGES   : ", snapshot->memory.allocated_pages);
    terminal_write("\nDISPLAY / FRAMEBUFFER\n");
    terminal_write("FRAMEBUFFERS  : "); terminal_write_u64(display_count); terminal_newline();
    terminal_write("RESOLUTION    : ");
    terminal_write_u64(display_width);
    terminal_write(" X ");
    terminal_write_u64(display_height);
    terminal_newline();
    terminal_write("COLOR DEPTH   : ");
    terminal_write_u64(display_bpp);
    terminal_write(" BPP\n");
    terminal_write("PITCH         : ");
    terminal_write_u64(display_pitch);
    terminal_write(" BYTES\n");
    terminal_write("MEMMAP ENTRIES: ");
    terminal_write_u64(memmap_count);
    terminal_newline();
}

static void render_page_4(const struct hwinfo_snapshot *snapshot) {
    terminal_write("DEVICE DISCOVERY STATUS\n");
    terminal_write("SMBIOS       : NOT QUERIED\n");
    terminal_write("ACPI         : NOT QUERIED\n");
    if (snapshot->pci_scan_ok) {
        terminal_write("PCI FUNCTIONS: "); terminal_write_u64(snapshot->pci.total_devices); terminal_newline();
        terminal_write("PCI BUSES    : "); terminal_write_u64(snapshot->pci.buses_scanned); terminal_newline();
        terminal_write("PCI STORED   : "); terminal_write_u64(snapshot->pci.stored_devices);
        if (snapshot->pci.truncated) terminal_write(" (TRUNCATED)");
        terminal_newline();
    } else {
        terminal_write("PCI          : SCAN FAILED\n");
    }
    terminal_write("STORAGE      : NOT ENUMERATED\n");
    terminal_write("USB          : NOT ENUMERATED\n");
    terminal_write("AUDIO        : NOT ENUMERATED\n");
    terminal_write("NETWORK      : INACTIVE\n");
    terminal_write("\nPRE-RELEASE SAFETY POLICY\n");
    terminal_write("NO NETWORK I/O\n");
    terminal_write("NO DMA SETUP\n");
    terminal_write("NO DEVICE DRIVER INIT\n");
    terminal_write("NO DEVICE CONFIG WRITES\n");
    terminal_write("NO BAR PROBING / BUS MASTER\n");
    terminal_write("TYPE PCI FOR DEVICE DETAILS\n");
}

static void render_page(const struct hwinfo_snapshot *snapshot, uint32_t page) {
    render_header(page);
    if (page == 0u) render_page_1(snapshot);
    else if (page == 1u) render_page_2(&snapshot->cpu);
    else if (page == 2u) render_page_3(snapshot);
    else render_page_4(snapshot);

    terminal_newline();
    terminal_write("PGUP: PREV  PGDN: NEXT  ESC: EXIT\n");
}

void hwinfo_show(void) {
    struct hwinfo_snapshot snapshot;
    cpu_collect(&snapshot.cpu);
    memory_get_stats(&snapshot.memory);
    snapshot.pci_scan_ok = xa_pci_scan(NULL, 0u, &snapshot.pci);

    uint32_t page = 0;
    for (;;) {
        render_page(&snapshot, page);
        int key = keyboard_getchar();
        if (key == 27) {
            terminal_clear();
            return;
        }
        if (key == XA_KEY_PAGEUP) {
            if (page > 0u) --page;
            else speaker_beep_ms(35);
        } else if (key == XA_KEY_PAGEDOWN) {
            if (page + 1u < HWINFO_PAGE_COUNT) ++page;
            else speaker_beep_ms(35);
        }
    }
}
