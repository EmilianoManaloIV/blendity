## 2026-12-03 (round 659): Queue Vulkan presentation behind scene rendering

**Asked:** Reduce delays while posing a physics-enabled rig on the Vulkan viewport.

**Changed (task 0659, ADR 0159)**
- Record presentation in its independently retired command buffer while the scene render is still on the graphics queue.
- Keep the dependency from scene writes to presentation reads and the retirement rules for host access.

**Checked:** In SideRail with physics active, missed 16.67 ms deadlines fell from 133 of 240 movements to 18. Standalone Shinano met the budget on all 120 IK movements and missed it on 6 of 120 FK movements.

<!-- docs/ARCHITECTURE.md -->
append:
## Round 659: Vulkan presentation recording

A window can prepare the next presentation buffer while its scene render completes on the same graphics queue. The queue orders image access and each presentation slot's fence protects reuse. See [ADR 0159](decisions/0159-vulkan-queued-presentation.md).

<!-- docs/PERFORMANCE.md -->
append:
## Round 659: Vulkan presentation during a physics-enabled pose

Queued Vulkan presentation reduced SideRail's mean editor work from 18.47 to 11.42 ms for IK and from 16.92 to 11.65 ms for FK. The worst intervals were 22.31 and 22.90 ms. Each movement stepped springs once and processed 57 chains. See [task 0659](tasks/0659-vulkan-queued-presentation.md) for the alternating comparison and all four fixture and gesture results.
