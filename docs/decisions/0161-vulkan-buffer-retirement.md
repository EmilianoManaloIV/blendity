# 0161: Separate logical mesh eviction from Vulkan buffer release

- **Status:** accepted
- **Date:** 2026-12-03
- **Requirements:** R-13, Q-07
- **Builds on:** ADR 0159 and the existing mesh and skin cache age policies.

## Context

A periodic age sweep can retire ten meshes in one movement frame. The measured release calls accounted for roughly 12–14 ms. Releasing one mesh per frame repeatedly invalidates the packed row and transparency caches, and waiting until mouse release would defer the same burst. The ordinary mesh and skin stand cache paths both reach the raster mesh removal API.

## Decision

Use a single device-owned retirement worker for detached Vulkan buffers and memory. Scene completion and logical ownership changes remain with the renderer. Slot reuse and cancellation of pending uploads happen before work is handed off. Shared bookkeeping and descriptor pools remain serialized with rendering.

Charge queued and actively freeing memory until physical release. Queue up to 32 mesh batches, with a combined allocation limit of 128 or one sixteenth of the device's maximum allocation count, whichever is smaller. Cap the pending bytes at 128 MiB or one sixteenth of reported device-local memory, whichever is smaller. Use 32 MiB when memory size is unknown. Charge the Vulkan memory requirement for each allocation. Drain on queue saturation or explicit editor mesh-budget pressure. The raster and its ray shadows share one device allocation count. Drain pending frees before allocating at the device limit, and refuse the allocation if the count is still at the limit. Retry once if a memory allocation fails under pressure and retirement freed memory. Use synchronous release when a batch cannot be queued.

Join work before destroying the device. Limit the worker payload to the detached ordinary and skin buffers. In the clean skin-stand burst, skin and ordinary buffers took 9.85 ms and 4.23 ms respectively. Descriptor frees took 0.006 ms in total.

Space physical frees by 8 ms between mesh batches. Allow about one 60 Hz frame before starting a new burst after the existing worker has gone idle. The pauses are interruptible. An explicit drain, allocation pressure or device shutdown wakes the worker to release pending allocations immediately. Logical eviction still takes effect in one sweep.

## Consequences

An idle age sweep can retire IDs together while separate releases proceed during held motion. Driver contention, immediate reuse, memory-pressure limits and teardown need verification. Pressure handling can still require synchronous work. The owner approved this decision in the Blendity Hub.

Sources: [Vulkan buffer lifetime](https://docs.vulkan.org/refpages/latest/refpages/source/vkDestroyBuffer.html), [memory lifetime](https://docs.vulkan.org/refpages/latest/refpages/source/vkFreeMemory.html), [device memory allocation limit](https://docs.vulkan.org/refpages/latest/refpages/source/vkAllocateMemory.html#VUID-vkAllocateMemory-maxMemoryAllocationCount-04101), [descriptor-pool synchronization](https://docs.vulkan.org/refpages/latest/refpages/source/vkFreeDescriptorSets.html), and [task 0664](../tasks/0664-vulkan-mesh-retirement.md).
