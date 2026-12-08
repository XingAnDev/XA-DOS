#include "xa.h"
#include "limine_min.h"
#include "xa_fs.h"
#include "xa_memory.h"
#include "xa_exec.h"
#include "xa_hwinfo.h"
#include "xa_firmware.h"
#include "xa_net_stack.h"

__attribute__((used, section(".limine_requests_start")))
static volatile uint64_t xa_requests_start[] = LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".limine_requests")))
static volatile uint64_t xa_base_revision[] = LIMINE_BASE_REVISION(6);

__attribute__((used, section(".limine_requests")))
volatile struct limine_framebuffer_request xa_framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0,
    .response = 0
};

__attribute__((used, section(".limine_requests")))
volatile struct limine_memmap_request xa_memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID,
    .revision = 0,
    .response = 0
};


__attribute__((used, section(".limine_requests")))
volatile struct limine_hhdm_request xa_hhdm_request = {
    .id = LIMINE_HHDM_REQUEST_ID,
    .revision = 0,
    .response = 0
};


__attribute__((used, section(".limine_requests")))
volatile struct limine_rsdp_request xa_rsdp_request = {
    .id = LIMINE_RSDP_REQUEST_ID, .revision = 0, .response = 0
};

__attribute__((used, section(".limine_requests")))
volatile struct limine_smbios_request xa_smbios_request = {
    .id = LIMINE_SMBIOS_REQUEST_ID, .revision = 0, .response = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_stack_size_request xa_stack_request = {
    .id = LIMINE_STACK_SIZE_REQUEST_ID,
    .revision = 0,
    .response = 0,
    .stack_size = 65536
};

__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t xa_requests_end[] = LIMINE_REQUESTS_END_MARKER;

static void early_stop(const char *reason) {
    serial_write("XA-DOS EARLY BOOT FAILURE: ");
    serial_write(reason);
    serial_write("\n");
    arch_halt();
}

void kmain(void) {
    arch_cli();
    serial_init();
    serial_write("XA-DOS: kernel entry reached.\n");

    if (!LIMINE_BASE_REVISION_SUPPORTED(xa_base_revision)) {
        early_stop("UNSUPPORTED LIMINE BASE REVISION");
    }

    struct limine_framebuffer_response *response = xa_framebuffer_request.response;
    if (response == 0 || response->framebuffer_count == 0 || response->framebuffers == 0) {
        early_stop("NO FRAMEBUFFER PROVIDED");
    }

    struct limine_framebuffer *fb = response->framebuffers[0];
    if (fb == 0 || !terminal_init(fb->address, fb->width, fb->height, fb->pitch,
                                  fb->bpp, fb->memory_model,
                                  fb->red_mask_size, fb->red_mask_shift,
                                  fb->green_mask_size, fb->green_mask_shift,
                                  fb->blue_mask_size, fb->blue_mask_shift)) {
        early_stop("UNSUPPORTED FRAMEBUFFER FORMAT (NEED 32-BIT RGB)");
    }

    keyboard_init();
    timer_init();

    if (xa_hhdm_request.response == 0) early_stop("NO HHDM RESPONSE");
    if (!memory_init(xa_memmap_request.response, xa_hhdm_request.response->offset)) {
        early_stop("PHYSICAL MEMORY MANAGER INITIALIZATION FAILED");
    }
    if (!memory_self_test()) early_stop("PHYSICAL MEMORY / HEAP SELF-TEST FAILED");
    struct limine_memmap_response *memmap = xa_memmap_request.response;
    if (memmap == 0 || memmap->entries == 0) early_stop("INVALID MEMORY MAP RESPONSE");
    hwinfo_init(fb->width, fb->height, fb->pitch, fb->bpp,
                response->framebuffer_count, memmap->entry_count);
    uint64_t smbios32 = xa_smbios_request.response != 0 ?
        (uint64_t)(uintptr_t)xa_smbios_request.response->entry_32 : 0u;
    uint64_t smbios64 = xa_smbios_request.response != 0 ?
        (uint64_t)(uintptr_t)xa_smbios_request.response->entry_64 : 0u;
    uint64_t rsdp = xa_rsdp_request.response != 0 ?
        (uint64_t)(uintptr_t)xa_rsdp_request.response->address : 0u;
    xa_firmware_init(smbios32, smbios64, rsdp,
                     xa_hhdm_request.response->offset, memmap);
    xa_net_init();
    bool virtual_memory_test_ok = vm_self_test();

    xa_fs_init();
    xa_exec_init();
    terminal_clear();
    terminal_write("XA-DOS VERSION " XA_VERSION "\n");
    terminal_write("INDEPENDENT X86-64 COMMAND-LINE OPERATING SYSTEM\n");
    terminal_write("---------------------------------------------\n");
    terminal_write("KERNEL INITIALIZATION ........ OK\n");
    terminal_write("FRAMEBUFFER CONSOLE .......... OK\n");
    terminal_write("PS/2 KEYBOARD POLLING ........ READY\n");
    terminal_write("MEMORY MAP ................... ");
    if (xa_memmap_request.response != 0) terminal_write("OK\n");
    else terminal_write("UNAVAILABLE\n");
    terminal_write("PHYSICAL PAGE ALLOCATOR ...... READY\n");
    terminal_write("KERNEL HEAP .................. READY\n");
    terminal_write("VIRTUAL MEMORY API ........... ");
    terminal_write(virtual_memory_test_ok ? "READY (SHARED SPACE)\n" : "SELF-TEST WARNING\n");
    terminal_write("XARFS RAM FILESYSTEM ......... READY (VOLATILE)\n");
    terminal_write("XAE V1/V2 VIRTUAL MACHINE ... READY\n");
    terminal_write("SMBIOS / ACPI PARSING .......... READY (PASSIVE)\n");
    terminal_write("NETWORK STACK ................. READY (LOOPBACK; NIC MANUAL)\n\n");

    speaker_beep_ms(1000);
    shell_run();
}
