#include "xa_block.h"

bool xa_block_read(const xa_block_device_t *device, uint64_t lba,
                   uint32_t sector_count, void *buffer) {
    if (device == NULL || buffer == NULL || device->read == NULL ||
        device->sector_size != XA_BLOCK_SECTOR_SIZE || sector_count == 0u ||
        sector_count > XA_BLOCK_MAX_TRANSFER_SECTORS) return false;
    if (lba >= device->sector_count || (uint64_t)sector_count > device->sector_count - lba) return false;
    if ((size_t)sector_count > SIZE_MAX / device->sector_size) return false;
    return device->read(device->context, lba, sector_count, buffer);
}

bool xa_block_write(const xa_block_device_t *device, uint64_t lba,
                    uint32_t sector_count, const void *buffer) {
    if (device == NULL || buffer == NULL || device->write == NULL || device->read_only ||
        device->sector_size != XA_BLOCK_SECTOR_SIZE || sector_count == 0u ||
        sector_count > XA_BLOCK_MAX_TRANSFER_SECTORS) return false;
    if (lba >= device->sector_count || (uint64_t)sector_count > device->sector_count - lba) return false;
    if ((size_t)sector_count > SIZE_MAX / device->sector_size) return false;
    return device->write(device->context, lba, sector_count, buffer);
}

static bool slice_read(void *context, uint64_t lba, uint32_t count, void *buffer) {
    xa_block_slice_t *slice = (xa_block_slice_t *)context;
    if (slice == NULL || slice->parent == NULL || lba >= slice->sector_count ||
        (uint64_t)count > slice->sector_count - lba ||
        slice->start_lba > UINT64_MAX - lba) return false;
    return xa_block_read(slice->parent, slice->start_lba + lba, count, buffer);
}
static bool slice_write(void *context, uint64_t lba, uint32_t count, const void *buffer) {
    xa_block_slice_t *slice = (xa_block_slice_t *)context;
    if (slice == NULL || slice->parent == NULL || lba >= slice->sector_count ||
        (uint64_t)count > slice->sector_count - lba ||
        slice->start_lba > UINT64_MAX - lba) return false;
    return xa_block_write(slice->parent, slice->start_lba + lba, count, buffer);
}
bool xa_block_slice_init(xa_block_slice_t *slice, xa_block_device_t *view,
                         const xa_block_device_t *parent, const xa_partition_t *partition) {
    if (slice == NULL || view == NULL || parent == NULL || partition == NULL ||
        partition->sector_count == 0u || partition->first_lba >= parent->sector_count ||
        partition->sector_count > parent->sector_count - partition->first_lba ||
        parent->sector_size != XA_BLOCK_SECTOR_SIZE) return false;
    slice->parent = parent; slice->start_lba = partition->first_lba;
    slice->sector_count = partition->sector_count;
    view->context = slice; view->sector_count = partition->sector_count;
    view->sector_size = parent->sector_size; view->read_only = parent->read_only;
    view->read = slice_read; view->write = parent->write != NULL ? slice_write : NULL;
    return true;
}
