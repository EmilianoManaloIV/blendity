# 0159: Vulkan presentation can record before the deferred scene completes

- **Status:** accepted
- **Date:** 2026-12-03
- **Requirements:** R-13, Q-07
- **Builds on:** Task 0204, Views without the wait.

## Context

The Vulkan window compositor has two independently fenced command buffers. It waits for the selected slot before writing its staging memory. It then calls the shared `begin()` helper, which also waits for the deferred scene render even though the compositor records into a different buffer. In SideRail, that second wait coincided with about 4.85–6.24 ms of median host time per presentation run. The scratch experiment in task 0659 reduced missed intervals and left worst-case work above the requested budget.

## Decision

The window compositor may reset and record its own retired buffer while the scene is still rendering. Use the same graphics queue and an explicit device memory dependency before reading scene-color images. Keep independent fences for buffer and staging reuse, and the existing scene wait wherever CPU code reads renderer state or reuses the scene command buffer. Keep completed scene query results available to existing timing consumers.

Order the clear and view copies when they write intersecting pixels. The composition pass waits for those transfers before loading the attachment to blend UI. Its external dependencies make the blended result visible to readback. The scene pass also includes the transfer stage on its external dependencies, preserving order when a later scene render changes an image that presentation copied. Preserve source image lifetime through presentation copies and swapchain replacement.

## Consequences

The CPU can prepare presentation while the GPU finishes the scene. Some waiting can move to the next scene frame or presentation slot. Acceptance uses consecutive editor intervals and exact pixel checks. A successful presentation call records acceptance by the presentation queue. In mailbox mode the display engine can replace a pending frame, so the counter measures queue acceptance. Out-of-date and timed-out frames are skipped. Swapchain teardown retains the existing device-idle path. Vulkan without the swapchain maintenance extension has no explicit fence for completion of the presentation engine's last wait during teardown.

Sources: [Vulkan synchronization examples](https://docs.vulkan.org/guide/latest/synchronization_examples.html) · [Subpass dependency scopes](https://docs.vulkan.org/refpages/latest/refpages/source/VkSubpassDependency.html) · [Swapchain semaphore reuse](https://docs.vulkan.org/guide/latest/swapchain_semaphore_reuse.html).
