# XA-DOS memory subsystem (0.0.6)

## Physical memory manager

- Consumes Limine's memory map and HHDM response.
- Only `LIMINE_MEMMAP_USABLE` ranges are eligible for allocation.
- The first 1 MiB is excluded.
- A 4 KiB page bitmap manages physical addresses below 64 GiB.
- Allocations are contiguous, zero-filled, first-fit page runs.
- Free operations validate that every page belongs to a recorded usable range
  and is currently allocated; double frees are rejected.
- Bootloader-reclaimable, ACPI, framebuffer, kernel/module, and reserved ranges
  are not released to the allocator.

The bitmap is statically reserved in kernel BSS. The allocator is a single-core
bootstrap implementation and does not yet use locks or SMP-safe atomic updates.

## Kernel heap

`kmalloc` obtains one contiguous PMM run per allocation and stores a small
integrity-checked header in the first page. `kfree` returns the complete run.
This is a page-backed bootstrap heap rather than a slab allocator, so small
allocations consume at least one 4 KiB page.

## Virtual memory

The VMM can map, translate, and unmap 4 KiB pages in the current CR3 address
space. It creates missing page-table levels using PMM pages, supports writable
and user-accessible PTE flags, and invalidates the local TLB entry after a map
change. It does not split existing 2 MiB/1 GiB huge pages.

This is **one shared kernel address space**. XA-DOS does not yet construct
separate address spaces for processes, establish ring-3 execution, enable a
process-specific kernel stack, or perform inter-CPU TLB shootdowns.
