# XA-DOS memory subsystem (0.0.6)

The memory subsystem is a bootstrap implementation used by the kernel itself. It is not a complete virtual-memory or process-isolation system.

## Physical memory manager (PMM)

- Consumes Limine's memory-map response and HHDM response.
- Only `LIMINE_MEMMAP_USABLE` ranges are eligible for allocation.
- Physical addresses below 1 MiB are excluded.
- A 4 KiB page bitmap tracks physical addresses below 64 GiB (16,777,216 pages; 2 MiB bitmap).
- Up to 128 usable ranges are recorded.
- Allocations are contiguous, zero-filled, first-fit page runs.
- Allocation returns the physical base address; `0` indicates failure.
- Free operations validate alignment, eligible usable ranges, and allocation state; double frees are rejected.
- Bootloader-reclaimable, ACPI, framebuffer, kernel/module, and reserved ranges are not released to the allocator.

The bitmap and range table are statically reserved in kernel BSS. The allocator is a single-core bootstrap implementation and does not use locks or SMP-safe atomic updates. It linearly scans the page bitmap for a contiguous free run.

### PMM API

- `memory_init(memmap_response, hhdm_offset)` initializes the allocator.
- `pmm_alloc_page()` allocates one 4 KiB page.
- `pmm_alloc_pages(count)` allocates a contiguous run of pages.
- `pmm_free_page(physical)` / `pmm_free_pages(physical, count)` release allocated pages.
- `pmm_phys_to_virt(physical)` converts a physical address through HHDM.
- `memory_get_stats()` returns total/free/allocated pages and HHDM information.

## Kernel heap

`kmalloc()` obtains one contiguous PMM run per allocation and stores an integrity-checked header immediately before the returned pointer. `kfree()` validates the header guard and returns the entire run to PMM. `kfree(NULL)` succeeds.

This is a page-backed bootstrap heap, not a slab allocator. Even a small allocation consumes at least one 4 KiB page plus its header. It has no `realloc`, custom alignment argument, coalescing, or per-process heaps. The heap counters report active allocations and pages.

## Virtual memory

The VMM can map, translate, and unmap 4 KiB pages in the current CR3 address space.

- Missing page-table levels are allocated from PMM.
- `XA_VM_WRITE` requests writable page-table entries.
- `XA_VM_USER` requests user-accessible entries at the page-table levels and leaf.
- Local TLB entries are invalidated with `invlpg` after changes.
- Existing mappings are not overwritten by `vm_map_page()`.
- `vm_unmap_page()` removes a PTE but does not free the physical frame; the caller owns that decision.
- Walks that encounter an existing huge-page entry fail; 2 MiB/1 GiB pages are not split.

This is **one shared kernel address space**. XA-DOS does not yet construct separate address spaces for processes, establish ring-3 execution, install per-process kernel stacks, enforce user/kernel ownership, or perform inter-CPU TLB shootdowns. Setting the `XA_VM_USER` bit alone does not implement a user-mode process.

## Boot-time self-tests

The kernel allocates and writes a two-page PMM run, frees it, allocates a small heap object, writes and checks test bytes, and frees it. The VMM test maps a page at a test virtual address in the current address space, verifies translation, unmaps it, and returns the physical frame to PMM.

## Shell diagnostics

- `MEM` / `MEMMAP`: PMM total/free/allocated page counts, estimated free MiB, HHDM offset, and 64 GiB management limit.
- `HEAP`: active heap allocation count and active heap pages/bytes.
- `VMSTAT`: current CR3, page size, and the shared-address-space warning.

These are diagnostics for the current bootstrap implementation, not a complete process memory accounting system.
