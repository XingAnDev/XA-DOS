#include "xa.h"
#include "xa_ata.h"
#include "xa_ahci.h"

#define ATA_PRIMARY_IO 0x1F0u
#define ATA_PRIMARY_CTRL 0x3F6u
#define ATA_SECONDARY_IO 0x170u
#define ATA_SECONDARY_CTRL 0x376u
#define ATA_REG_DATA 0u
#define ATA_REG_ERROR 1u
#define ATA_REG_SECCOUNT 2u
#define ATA_REG_LBA0 3u
#define ATA_REG_LBA1 4u
#define ATA_REG_LBA2 5u
#define ATA_REG_HDDEVSEL 6u
#define ATA_REG_COMMAND 7u
#define ATA_REG_STATUS 7u
#define ATA_CMD_IDENTIFY 0xECu
#define ATA_CMD_READ 0x20u
#define ATA_CMD_WRITE 0x30u
#define ATA_CMD_READ_VERIFY 0x40u
#define ATA_CMD_FLUSH_CACHE XA_ATA_CMD_FLUSH_CACHE
#define ATA_CMD_FLUSH_CACHE_EXT XA_ATA_CMD_FLUSH_CACHE_EXT
#define ATA_SR_BSY 0x80u
#define ATA_SR_DRQ 0x08u
#define ATA_SR_ERR 0x01u
#define ATA_SR_DF 0x20u
#define ATA_POLL_LIMIT 200000u
#define ATA_LBA28_LIMIT XA_ATA_LBA28_LIMIT

struct ata_device {
    xa_ata_info_t info;
    xa_block_device_t block;
    uint16_t io;
    uint16_t control;
    uint8_t drive;
};

static struct ata_device devices[XA_ATA_MAX_DEVICES];
static size_t device_count;
static uint8_t sector_buffer[XA_BLOCK_SECTOR_SIZE];

static void ata_delay(struct ata_device *dev) {
    (void)arch_inb(dev->control);
    (void)arch_inb(dev->control);
    (void)arch_inb(dev->control);
    (void)arch_inb(dev->control);
}

static void ata_force_readonly(struct ata_device *dev, bool faulted) {
    if (dev == NULL) return;
    dev->info.write_armed = false;
    dev->block.read_only = true;
    if (faulted) dev->info.faulted = true;
}

/* One bounded SRST attempt. A failed command is never replayed automatically. */
static bool ata_soft_reset(struct ata_device *dev) {
    if (dev == NULL) return false;
    ++dev->info.reset_attempts;
    ata_force_readonly(dev, false);
    arch_outb(dev->control, 0x04u);
    /* ATA software reset assertion must be held for at least 5 microseconds.
       Alternate-status reads provide an I/O-delayed interval on legacy IDE. */
    for (uint32_t i = 0; i < 1000u; ++i) (void)arch_inb(dev->control);
    arch_outb(dev->control, 0x00u);
    for (uint32_t i = 0; i < ATA_POLL_LIMIT; ++i) {
        uint8_t status = arch_inb((uint16_t)(dev->io + ATA_REG_STATUS));
        if (status == 0u || status == 0xFFu) break;
        dev->info.last_status = status;
        if ((status & ATA_SR_BSY) == 0u) {
            if ((status & (ATA_SR_ERR | ATA_SR_DF)) != 0u) {
                dev->info.last_error = arch_inb((uint16_t)(dev->io + ATA_REG_ERROR));
                break;
            }
            ++dev->info.reset_successes;
            dev->info.faulted = false;
            arch_outb((uint16_t)(dev->io + ATA_REG_HDDEVSEL), (uint8_t)(0xA0u | (dev->drive << 4)));
            ata_delay(dev);
            return true;
        }
        __asm__ volatile("pause");
    }
    dev->info.faulted = true;
    ata_force_readonly(dev, true);
    return false;
}

/* Polls BSY/DRQ with a hard iteration bound and records ATA error state. */
static bool ata_wait(struct ata_device *dev, bool want_drq) {
    for (uint32_t i = 0; i < ATA_POLL_LIMIT; ++i) {
        uint8_t status = arch_inb((uint16_t)(dev->io + ATA_REG_STATUS));
        dev->info.last_status = status;
        if (status == 0u || status == 0xFFu) {
            /* Floating bus / absent device is not treated as a recoverable timeout. */
            dev->info.last_error = 0u;
            if (dev->info.present) ata_force_readonly(dev, true);
            return false;
        }
        if ((status & ATA_SR_BSY) != 0u) { __asm__ volatile("pause"); continue; }
        if ((status & (ATA_SR_ERR | ATA_SR_DF)) != 0u) {
            uint8_t command_error = arch_inb((uint16_t)(dev->io + ATA_REG_ERROR));
            (void)ata_soft_reset(dev);
            dev->info.last_status = status;
            dev->info.last_error = command_error;
            return false;
        }
        if (!want_drq || (status & ATA_SR_DRQ) != 0u) return true;
        __asm__ volatile("pause");
    }
    uint8_t timeout_status = arch_inb((uint16_t)(dev->io + ATA_REG_STATUS));
    uint8_t timeout_error = arch_inb((uint16_t)(dev->io + ATA_REG_ERROR));
    ++dev->info.timeout_errors;
    (void)ata_soft_reset(dev);
    dev->info.last_status = timeout_status;
    dev->info.last_error = timeout_error;
    return false;
}

static void ata_select(struct ata_device *dev, uint8_t head, uint32_t lba) {
    arch_outb((uint16_t)(dev->io + ATA_REG_HDDEVSEL),
              (uint8_t)(0xE0u | (dev->drive << 4) | head | ((lba >> 24) & 0x0Fu)));
    ata_delay(dev);
}

static void ata_model_string(char *out, size_t capacity, const uint16_t *words, size_t count) {
    size_t pos = 0u;
    for (size_t i = 0; i < count && pos + 1u < capacity; ++i) {
        uint8_t pair[2] = {(uint8_t)(words[i] >> 8), (uint8_t)words[i]};
        for (size_t j = 0; j < 2u && pos + 1u < capacity; ++j) {
            uint8_t c = pair[j]; out[pos++] = (c >= 32u && c <= 126u) ? (char)c : ' ';
        }
    }
    while (pos > 0u && out[pos - 1u] == ' ') --pos;
    out[pos] = '\0';
}

static bool ata_identify(struct ata_device *dev) {
    uint16_t words[256];
    xa_ata_identify_info_t parsed;
    arch_outb((uint16_t)(dev->io + ATA_REG_HDDEVSEL), (uint8_t)(0xA0u | (dev->drive << 4)));
    ata_delay(dev);
    if (!ata_wait(dev, false)) return false;
    arch_outb((uint16_t)(dev->io + ATA_REG_COMMAND), ATA_CMD_IDENTIFY);
    uint8_t status = arch_inb((uint16_t)(dev->io + ATA_REG_STATUS));
    if (status == 0u || status == 0xFFu) return false;
    if (!ata_wait(dev, true)) return false;
    uint8_t mid = arch_inb((uint16_t)(dev->io + ATA_REG_LBA1));
    uint8_t high = arch_inb((uint16_t)(dev->io + ATA_REG_LBA2));
    if (mid != 0u || high != 0u) return false; /* ATAPI / non-ATA device. */
    for (size_t i = 0; i < 256u; ++i) words[i] = arch_inw((uint16_t)(dev->io + ATA_REG_DATA));
    if (!ata_wait(dev, false)) return false;
    if (!xa_ata_identify_parse(words, &parsed)) return false;

    dev->info.sata = false;
    dev->info.ahci = false;
    dev->info.sector_size = XA_BLOCK_SECTOR_SIZE;
    dev->info.lba28 = parsed.lba28_supported;
    dev->info.lba48 = parsed.lba48_supported;
    dev->info.flush_cache_supported = parsed.flush_cache_supported || parsed.flush_cache_ext_supported;
    dev->info.flush_cache_ext_supported = parsed.flush_cache_ext_supported;
    dev->info.write_cache_supported = parsed.write_cache_supported;
    dev->info.write_cache_enabled = parsed.write_cache_enabled;
    dev->info.word87_valid = parsed.word87_valid;
    dev->info.flush_cache_enabled_reported = parsed.flush_cache_enabled_reported;
    dev->info.flush_cache_ext_enabled_reported = parsed.flush_cache_ext_enabled_reported;
    dev->info.identify_word83_valid = parsed.word83_valid;
    dev->info.identify_checksum_present = parsed.identify_checksum_present;
    dev->info.identify_checksum_valid = parsed.identify_checksum_valid;
    dev->info.identify_word83 = parsed.word83;
    dev->info.identify_word86 = parsed.word86;
    dev->info.identify_word87 = parsed.word87;
    dev->info.flush_command = parsed.flush_command;
    dev->info.native_sector_count = parsed.lba48_sector_count != 0u ?
                                    parsed.lba48_sector_count : parsed.lba28_sector_count;
    dev->info.sector_count = parsed.usable_sector_count; /* This PIO backend currently exposes LBA28 only. */
    dev->info.io_base = dev->io;
    ata_model_string(dev->info.serial, sizeof(dev->info.serial), &words[10], 10u);
    ata_model_string(dev->info.model, sizeof(dev->info.model), &words[27], 20u);
    dev->info.present = true;
    dev->info.faulted = false;
    dev->info.write_armed = false;
    dev->block.context = dev;
    dev->block.sector_count = dev->info.sector_count;
    dev->block.sector_size = XA_BLOCK_SECTOR_SIZE;
    dev->block.read_only = true;
    dev->block.read = NULL;
    dev->block.write = NULL;
    return true;
}

static bool ata_device_operational(struct ata_device *dev) {
    return dev != NULL && dev->info.present && !dev->info.faulted;
}

static bool ata_read_cb(void *context, uint64_t lba, uint32_t count, void *buffer) {
    struct ata_device *dev = (struct ata_device *)context;
    if (!ata_device_operational(dev) || buffer == NULL || count == 0u ||
        lba >= dev->info.sector_count || (uint64_t)count > dev->info.sector_count - lba ||
        lba + count > ATA_LBA28_LIMIT) return false;
    ata_select(dev, 0u, (uint32_t)lba);
    if (!ata_wait(dev, false)) return false;
    uint8_t *out = (uint8_t *)buffer;
    for (uint32_t n = 0; n < count; ++n) {
        uint32_t sector = (uint32_t)(lba + n);
        dev->info.last_lba = sector;
        ata_select(dev, 0u, sector);
        arch_outb((uint16_t)(dev->io + ATA_REG_SECCOUNT), 1u);
        arch_outb((uint16_t)(dev->io + ATA_REG_LBA0), (uint8_t)sector);
        arch_outb((uint16_t)(dev->io + ATA_REG_LBA1), (uint8_t)(sector >> 8));
        arch_outb((uint16_t)(dev->io + ATA_REG_LBA2), (uint8_t)(sector >> 16));
        arch_outb((uint16_t)(dev->io + ATA_REG_COMMAND), ATA_CMD_READ);
        if (!ata_wait(dev, true)) { ++dev->info.read_errors; return false; }
        for (size_t i = 0; i < 256u; ++i) {
            uint16_t word = arch_inw((uint16_t)(dev->io + ATA_REG_DATA));
            sector_buffer[i * 2u] = (uint8_t)word;
            sector_buffer[i * 2u + 1u] = (uint8_t)(word >> 8);
        }
        for (size_t i = 0; i < sizeof(sector_buffer); ++i)
            out[(size_t)n * sizeof(sector_buffer) + i] = sector_buffer[i];
        if (!ata_wait(dev, false)) { ++dev->info.read_errors; return false; }
    }
    return true;
}

static bool ata_flush_device(struct ata_device *dev) {
    if (!ata_device_operational(dev) || dev->info.flush_command == 0u) return false;
    ata_select(dev, 0u, 0u);
    if (!ata_wait(dev, false)) return false;
    arch_outb((uint16_t)(dev->io + ATA_REG_COMMAND), dev->info.flush_command);
    if (!ata_wait(dev, false)) {
        ata_force_readonly(dev, true);
        return false;
    }
    return true;
}

static bool ata_write_cb(void *context, uint64_t lba, uint32_t count, const void *buffer) {
    struct ata_device *dev = (struct ata_device *)context;
    if (!ata_device_operational(dev) || buffer == NULL || !dev->info.write_armed ||
        dev->block.read_only || dev->info.flush_command == 0u || count == 0u ||
        lba >= dev->info.sector_count || (uint64_t)count > dev->info.sector_count - lba ||
        lba + count > ATA_LBA28_LIMIT) return false;
    ata_select(dev, 0u, (uint32_t)lba);
    if (!ata_wait(dev, false)) { ++dev->info.write_errors; ata_force_readonly(dev, true); return false; }
    const uint8_t *src = (const uint8_t *)buffer;
    for (uint32_t n = 0; n < count; ++n) {
        uint32_t sector = (uint32_t)(lba + n);
        dev->info.last_lba = sector;
        ata_select(dev, 0u, sector);
        arch_outb((uint16_t)(dev->io + ATA_REG_SECCOUNT), 1u);
        arch_outb((uint16_t)(dev->io + ATA_REG_LBA0), (uint8_t)sector);
        arch_outb((uint16_t)(dev->io + ATA_REG_LBA1), (uint8_t)(sector >> 8));
        arch_outb((uint16_t)(dev->io + ATA_REG_LBA2), (uint8_t)(sector >> 16));
        arch_outb((uint16_t)(dev->io + ATA_REG_COMMAND), ATA_CMD_WRITE);
        if (!ata_wait(dev, true)) {
            ++dev->info.write_errors; ata_force_readonly(dev, true); return false;
        }
        for (size_t i = 0; i < 256u; ++i) {
            uint16_t word = (uint16_t)src[(size_t)n * 512u + i * 2u] |
                            (uint16_t)((uint16_t)src[(size_t)n * 512u + i * 2u + 1u] << 8);
            arch_outw((uint16_t)(dev->io + ATA_REG_DATA), word);
        }
        if (!ata_wait(dev, false)) {
            ++dev->info.write_errors; ata_force_readonly(dev, true); return false;
        }
    }
    if (!ata_flush_device(dev)) {
        ++dev->info.write_errors; ata_force_readonly(dev, true); return false;
    }
    return true;
}

size_t xa_ata_probe(void) {
    device_count = 0u;
    for (size_t i = 0; i < XA_ATA_PIO_DEVICE_COUNT; ++i) {
        uint8_t *p = (uint8_t *)&devices[i].info;
        for (size_t j = 0; j < sizeof(devices[i].info); ++j) p[j] = 0u;
        devices[i].block.read_only = true;
        devices[i].block.read = NULL;
        devices[i].block.write = NULL;
        devices[i].block.context = &devices[i];
        devices[i].block.sector_count = 0u;
        devices[i].block.sector_size = XA_BLOCK_SECTOR_SIZE;
    }
    const uint16_t io[2] = {ATA_PRIMARY_IO, ATA_SECONDARY_IO};
    const uint16_t control[2] = {ATA_PRIMARY_CTRL, ATA_SECONDARY_CTRL};
    size_t found = 0u;
    for (size_t channel = 0; channel < 2u; ++channel) {
        for (uint8_t drive = 0u; drive < 2u; ++drive) {
            struct ata_device *dev = &devices[channel * 2u + drive];
            dev->io = io[channel]; dev->control = control[channel]; dev->drive = drive;
            dev->info.channel = (uint8_t)channel; dev->info.unit = drive;
            dev->info.io_base = io[channel];
            if (ata_identify(dev)) {
                dev->block.read = ata_read_cb;
                dev->block.write = ata_write_cb;
                ++found;
            }
        }
    }
    size_t ahci_slots = xa_ahci_probe();
    for (size_t i = 0; i < ahci_slots && i < XA_ATA_AHCI_DEVICE_COUNT; ++i) {
        xa_ata_info_t info;
        if (xa_ahci_get_info(i, &info)) ++found;
    }
    device_count = XA_ATA_MAX_DEVICES;
    return found;
}

bool xa_ata_get_info(size_t index, xa_ata_info_t *out) {
    if (index >= device_count || out == NULL) return false;
    if (index >= XA_ATA_PIO_DEVICE_COUNT)
        return xa_ahci_get_info(index - XA_ATA_PIO_DEVICE_COUNT, out);
    if (!devices[index].info.present) return false;
    const uint8_t *src = (const uint8_t *)&devices[index].info;
    uint8_t *dst = (uint8_t *)out;
    for (size_t i = 0; i < sizeof(*out); ++i) dst[i] = src[i];
    return true;
}

const xa_block_device_t *xa_ata_get_block(size_t index) {
    if (index >= device_count) return NULL;
    if (index >= XA_ATA_PIO_DEVICE_COUNT)
        return xa_ahci_get_block(index - XA_ATA_PIO_DEVICE_COUNT);
    if (!devices[index].info.present) return NULL;
    return &devices[index].block;
}

bool xa_ata_arm_write(size_t index, bool enable) {
    if (index >= device_count) return false;
    if (index >= XA_ATA_PIO_DEVICE_COUNT) return !enable && xa_ahci_get_block(index - XA_ATA_PIO_DEVICE_COUNT) != NULL;
    if (!devices[index].info.present) return false;
    struct ata_device *dev = &devices[index];
    if (enable && (dev->info.faulted || dev->info.flush_command == 0u ||
                   !dev->info.flush_cache_supported)) return false;
    if (!enable) ata_force_readonly(dev, false);
    else {
        dev->info.write_armed = true;
        dev->block.read_only = false;
    }
    return true;
}

bool xa_ata_flush(size_t index) {
    if (index >= device_count) return false;
    /* A successful return means an actual ATA cache-flush command completed.
       AHCI currently has no flush command path and must not report a fake success. */
    if (index >= XA_ATA_PIO_DEVICE_COUNT) return false;
    if (!devices[index].info.present) return false;
    struct ata_device *dev = &devices[index];
    if (!ata_flush_device(dev)) {
        ata_force_readonly(dev, true);
        return false;
    }
    return true;
}

bool xa_ata_verify(size_t index, uint64_t *failed_lba_out) {
    if (index >= device_count) return false;
    if (index >= XA_ATA_PIO_DEVICE_COUNT) {
        if (failed_lba_out != NULL) *failed_lba_out = 0u;
        return false; /* ATA READ VERIFY is not available through this AHCI backend. */
    }
    if (!devices[index].info.present || devices[index].info.faulted) return false;
    struct ata_device *dev = &devices[index];
    ata_select(dev, 0u, 0u);
    if (!ata_wait(dev, false)) return false;
    uint64_t lba = 0u;
    while (lba < dev->info.sector_count) {
        uint64_t remaining = dev->info.sector_count - lba;
        uint8_t count = (uint8_t)(remaining > 255u ? 255u : remaining);
        dev->info.last_lba = lba;
        ata_select(dev, 0u, (uint32_t)lba);
        arch_outb((uint16_t)(dev->io + ATA_REG_SECCOUNT), count);
        arch_outb((uint16_t)(dev->io + ATA_REG_LBA0), (uint8_t)lba);
        arch_outb((uint16_t)(dev->io + ATA_REG_LBA1), (uint8_t)(lba >> 8));
        arch_outb((uint16_t)(dev->io + ATA_REG_LBA2), (uint8_t)(lba >> 16));
        arch_outb((uint16_t)(dev->io + ATA_REG_COMMAND), ATA_CMD_READ_VERIFY);
        if (!ata_wait(dev, false)) {
            ++dev->info.read_errors;
            if (failed_lba_out != NULL) *failed_lba_out = lba;
            return false;
        }
        lba += count;
    }
    if (failed_lba_out != NULL) *failed_lba_out = UINT64_MAX;
    return true;
}
