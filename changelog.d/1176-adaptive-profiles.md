## 2026-12-25 (round 1176): Adaptive Live Link profiles

**Asked:** Keep Live Link responsive on slower hardware and give artists a choice of performance profiles.

**Changed (task 1176, ADRs 0055 and 0123)**

- Set preview intervals, queue memory, proxy complexity and texture size for Balanced, Maximum, Efficient and Custom. Adjust preview pacing using sampled frame time, receiver backlog and available memory, with a reason for each budget adjustment.

**Checked:** The focused transport suite passed 264 checks across four rounds. Joined sender and receiver verification is pending.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets
Live Link preview rates and memory budgets adapt under Balanced, Maximum, Efficient and Custom profiles.

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `transport::Adaptive` (`editor/artist126/transport/a126_transport_profile.*`) | Profile budgets and adjustment reasons for interactive geometry and map transfers | Live Link sender | task 1176 |
