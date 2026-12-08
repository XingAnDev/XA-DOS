#include "xa.h"
#include "xa_ata.h"
#include "xa_ahci.h"
#include "xa_block.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define PRIMARY_IO 0x1F0u
#define PRIMARY_CTRL 0x3F6u
#define SECONDARY_IO 0x170u
#define SECONDARY_CTRL 0x376u
#define STATUS_BSY 0x80u
#define STATUS_DRQ 0x08u
#define STATUS_ERR 0x01u
#define CMD_IDENTIFY 0xECu
#define CMD_READ 0x20u
#define CMD_WRITE 0x30u
#define CMD_FLUSH 0xE7u
#define CMD_FLUSH_EXT 0xEAu

static uint16_t identify_words[256];
static uint8_t status_by_channel[2];
static uint8_t error_by_channel[2];
static uint8_t selected_drive[2];
static uint8_t command_by_channel[2];
static uint32_t data_index[2];
static uint32_t write_index[2];
static bool reset_asserted[2];
static bool fail_next_read;
static bool fail_next_write;
static bool timeout_next_read;
static bool timeout_next_write;
static uint8_t last_flush_command;

static int channel_for_port(uint16_t port) {
    if (port >= PRIMARY_IO && port <= PRIMARY_IO + 7u) return 0;
    if (port >= SECONDARY_IO && port <= SECONDARY_IO + 7u) return 1;
    if (port == PRIMARY_CTRL) return 0;
    if (port == SECONDARY_CTRL) return 1;
    return -1;
}

static bool selected_device_present(int channel) {
    return channel == 0 && selected_drive[channel] == 0u;
}

void arch_outb(uint16_t port, uint8_t value) {
    int channel = channel_for_port(port);
    if (channel < 0) return;
    uint16_t io = channel == 0 ? PRIMARY_IO : SECONDARY_IO;
    if (port == io + 6u) {
        selected_drive[channel] = (uint8_t)((value >> 4) & 1u);
        if (!selected_device_present(channel)) status_by_channel[channel] = 0u;
        else if (status_by_channel[channel] == 0u) status_by_channel[channel] = 0x40u;
        return;
    }
    if (port == (channel == 0 ? PRIMARY_CTRL : SECONDARY_CTRL)) {
        if (value == 0x04u) reset_asserted[channel] = true;
        else if (value == 0u && reset_asserted[channel]) {
            reset_asserted[channel] = false;
            status_by_channel[channel] = selected_device_present(channel) ? 0x40u : 0u;
            error_by_channel[channel] = 0u;
        }
        return;
    }
    if (port != io + 7u) return;
    if (!selected_device_present(channel)) { status_by_channel[channel] = 0u; return; }
    command_by_channel[channel] = value;
    if (value == CMD_READ && fail_next_read) {
        fail_next_read = false; status_by_channel[channel] = 0x41u; error_by_channel[channel] = 0x04u; return;
    }
    if (value == CMD_WRITE && fail_next_write) {
        fail_next_write = false; status_by_channel[channel] = 0x41u; error_by_channel[channel] = 0x04u; return;
    }
    if (value == CMD_READ && timeout_next_read) {
        timeout_next_read = false; status_by_channel[channel] = STATUS_BSY; return;
    }
    if (value == CMD_WRITE && timeout_next_write) {
        timeout_next_write = false; status_by_channel[channel] = STATUS_BSY; return;
    }
    if (value == CMD_IDENTIFY) {
        data_index[channel] = 0u; status_by_channel[channel] = 0x48u;
    } else if (value == CMD_READ) {
        data_index[channel] = 0u; status_by_channel[channel] = 0x48u;
    } else if (value == CMD_WRITE) {
        write_index[channel] = 0u; status_by_channel[channel] = 0x48u;
    } else if (value == CMD_FLUSH || value == CMD_FLUSH_EXT) {
        last_flush_command = value; status_by_channel[channel] = 0x40u;
    } else if (value == 0x40u) {
        status_by_channel[channel] = 0x40u;
    } else {
        status_by_channel[channel] = 0x40u;
    }
}

uint8_t arch_inb(uint16_t port) {
    int channel = channel_for_port(port);
    if (channel < 0) return 0u;
    uint16_t io = channel == 0 ? PRIMARY_IO : SECONDARY_IO;
    if (!selected_device_present(channel)) return 0u;
    if (port == io + 7u || port == (channel == 0 ? PRIMARY_CTRL : SECONDARY_CTRL))
        return status_by_channel[channel];
    if (port == io + 1u) return error_by_channel[channel];
    if (port == io + 4u || port == io + 5u) return 0u;
    return 0u;
}

uint16_t arch_inw(uint16_t port) {
    int channel = channel_for_port(port);
    if (channel != 0 || port != PRIMARY_IO || !selected_device_present(channel)) return 0xFFFFu;
    if (command_by_channel[channel] == CMD_IDENTIFY) {
        uint32_t index = data_index[channel]++;
        uint16_t value = index < 256u ? identify_words[index] : 0u;
        if (data_index[channel] >= 256u) status_by_channel[channel] = 0x40u;
        return value;
    }
    if (command_by_channel[channel] == CMD_READ) {
        uint32_t index = data_index[channel]++;
        if (data_index[channel] >= 256u) status_by_channel[channel] = 0x40u;
        return (uint16_t)(0xA500u | (uint16_t)(index & 0xFFu));
    }
    return 0u;
}

void arch_outw(uint16_t port, uint16_t value) {
    (void)value;
    if (port != PRIMARY_IO || !selected_device_present(0)) return;
    if (command_by_channel[0] == CMD_WRITE && (status_by_channel[0] & STATUS_DRQ) != 0u) {
        ++write_index[0];
        if (write_index[0] >= 256u) status_by_channel[0] = 0x40u;
    }
}

void arch_outl(uint16_t port, uint32_t value) { (void)port; (void)value; }
uint32_t arch_inl(uint16_t port) { (void)port; return 0u; }
void arch_cli(void) {}
void arch_halt(void) { for (;;) {} }

static void reset_fake(bool flush_ext, bool flush_supported) {
    memset(identify_words, 0, sizeof(identify_words));
    memset(status_by_channel, 0, sizeof(status_by_channel));
    memset(error_by_channel, 0, sizeof(error_by_channel));
    memset(selected_drive, 0, sizeof(selected_drive));
    memset(command_by_channel, 0, sizeof(command_by_channel));
    memset(data_index, 0, sizeof(data_index));
    memset(write_index, 0, sizeof(write_index));
    memset(reset_asserted, 0, sizeof(reset_asserted));
    fail_next_read = fail_next_write = timeout_next_read = timeout_next_write = false;
    last_flush_command = 0u;
    status_by_channel[0] = 0x40u;
    identify_words[49] = (uint16_t)(1u << 9);
    identify_words[60] = 16384u;
    identify_words[83] = 0x4000u;
    if (flush_supported) identify_words[83] |= (uint16_t)(1u << 12);
    if (flush_ext) identify_words[83] |= (uint16_t)((1u << 13) | (1u << 10));
    identify_words[82] = (uint16_t)(1u << 5);
    identify_words[85] = (uint16_t)(1u << 5);
    identify_words[86] = (uint16_t)((flush_supported ? 1u << 12 : 0u) | (flush_ext ? 1u << 13 : 0u));
    identify_words[87] = 0x4000u;
    identify_words[100] = 16384u;
}

static xa_ata_info_t probe_one(void) {
    assert(xa_ata_probe() == 1u);
    xa_ata_info_t info;
    assert(xa_ata_get_info(0u, &info));
    return info;
}

static void test_identify_and_successful_write_flush(void) {
    reset_fake(false, true);
    xa_ata_info_t info = probe_one();
    assert(info.present && info.lba28 && info.flush_cache_supported);
    assert(info.flush_command == CMD_FLUSH && info.write_cache_supported && info.write_cache_enabled);
    const xa_block_device_t *dev = xa_ata_get_block(0u);
    assert(dev != NULL && dev->read_only);
    assert(xa_ata_arm_write(0u, true));
    uint8_t sector[512]; memset(sector, 0x5A, sizeof(sector));
    assert(xa_block_write(dev, 10u, 1u, sector));
    assert(last_flush_command == CMD_FLUSH && write_index[0] == 256u);
    assert(xa_ata_get_info(0u, &info) && info.write_armed && !info.faulted);
}

static void test_flush_cache_ext_fallback(void) {
    reset_fake(true, false);
    xa_ata_info_t info = probe_one();
    assert(info.lba48 && info.flush_cache_ext_supported);
    assert(info.flush_cache_supported && info.flush_command == CMD_FLUSH_EXT);
    assert(xa_ata_arm_write(0u, true));
    uint8_t sector[512] = {0};
    assert(xa_block_write(xa_ata_get_block(0u), 1u, 1u, sector));
    assert(last_flush_command == CMD_FLUSH_EXT);
}

static void test_no_flush_command_stays_readonly(void) {
    reset_fake(false, false);
    xa_ata_info_t info = probe_one();
    assert(info.present && info.flush_command == 0u);
    assert(!xa_ata_arm_write(0u, true));
    assert(xa_ata_get_block(0u)->read_only);
}

static void test_command_error_and_timeout_recovery(void) {
    reset_fake(false, true);
    xa_ata_info_t info = probe_one();
    uint8_t sector[512];
    fail_next_read = true;
    assert(!xa_block_read(xa_ata_get_block(0u), 0u, 1u, sector));
    assert(xa_ata_get_info(0u, &info));
    assert(info.read_errors == 1u && info.last_error == 0x04u);
    assert(info.reset_attempts == 1u && info.reset_successes == 1u && !info.faulted);

    timeout_next_read = true;
    assert(!xa_block_read(xa_ata_get_block(0u), 0u, 1u, sector));
    assert(xa_ata_get_info(0u, &info));
    assert(info.timeout_errors == 1u && info.reset_attempts == 2u && info.reset_successes == 2u);
}

static void test_write_error_disarms_and_faults_device(void) {
    reset_fake(false, true);
    (void)probe_one();
    assert(xa_ata_arm_write(0u, true));
    fail_next_write = true;
    uint8_t sector[512] = {0};
    assert(!xa_block_write(xa_ata_get_block(0u), 0u, 1u, sector));
    xa_ata_info_t info;
    assert(xa_ata_get_info(0u, &info));
    assert(info.write_errors == 1u && !info.write_armed && info.faulted);
    assert(xa_ata_get_block(0u)->read_only);
    assert(!xa_ata_arm_write(0u, true));
}

int main(void) {
    test_identify_and_successful_write_flush();
    test_flush_cache_ext_fallback();
    test_no_flush_command_stays_readonly();
    test_command_error_and_timeout_recovery();
    test_write_error_disarms_and_faults_device();
    puts("ata_pio_mock_test: PASS");
    return 0;
}

/* The ATA PIO unit harness leaves the privileged AHCI backend detached. */
size_t xa_ahci_probe(void) { return 0u; }
bool xa_ahci_get_info(size_t index, xa_ata_info_t *out) {
    (void)index; (void)out; return false;
}
const xa_block_device_t *xa_ahci_get_block(size_t index) {
    (void)index; return NULL;
}
void xa_ahci_get_stats(xa_ahci_stats_t *out) { (void)out; }
