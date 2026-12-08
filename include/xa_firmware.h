#ifndef XA_FIRMWARE_H
#define XA_FIRMWARE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct limine_memmap_response;

#define XA_FW_TEXT_MAX 64u
#define XA_ACPI_TABLE_MAX 256u

typedef bool (*xa_fw_read_fn)(void *context, uint64_t address,
                              void *destination, size_t length);

typedef struct {
    bool valid;
    uint8_t major;
    uint8_t minor;
    char vendor[XA_FW_TEXT_MAX];
    char product[XA_FW_TEXT_MAX];
    char board_vendor[XA_FW_TEXT_MAX];
    char board_product[XA_FW_TEXT_MAX];
    char bios_vendor[XA_FW_TEXT_MAX];
    char bios_version[XA_FW_TEXT_MAX];
    char bios_date[XA_FW_TEXT_MAX];
    char processor_version[XA_FW_TEXT_MAX];
    uint16_t memory_devices;
    uint16_t populated_memory_devices;
} xa_smbios_info_t;

typedef struct {
    bool valid;
    uint8_t revision;
    bool xsdt;
    uint16_t table_count;
    uint16_t apic_count;
    uint16_t fadt_count;
    uint16_t hpet_count;
    uint16_t mcfg_count;
    uint16_t dsdt_count;
    uint16_t ssdt_count;
} xa_acpi_info_t;

bool xa_smbios_parse(uint64_t entry_address, xa_fw_read_fn reader,
                     void *context, xa_smbios_info_t *out);
bool xa_acpi_parse(uint64_t rsdp_address, xa_fw_read_fn reader,
                   void *context, xa_acpi_info_t *out);

void xa_firmware_init(uint64_t smbios32_entry, uint64_t smbios64_entry,
                      uint64_t rsdp_address, uint64_t hhdm_offset,
                      const struct limine_memmap_response *memmap);
void xa_firmware_show(void);
void xa_firmware_get_smbios(xa_smbios_info_t *out);
void xa_firmware_get_acpi(xa_acpi_info_t *out);

#endif
