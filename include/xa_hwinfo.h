#ifndef XA_HWINFO_H
#define XA_HWINFO_H

#include <stdint.h>

/* Bootloader-provided display metadata only; no device is activated here. */
void hwinfo_init(uint64_t framebuffer_width, uint64_t framebuffer_height,
                 uint64_t framebuffer_pitch, uint16_t framebuffer_bpp,
                 uint64_t framebuffer_count, uint64_t memmap_entry_count);

/* Interactive, keyboard-only, passive hardware report. */
void hwinfo_show(void);

#endif
