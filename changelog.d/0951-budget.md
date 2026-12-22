## 2026-12-21 (round 951): Scene budgets for Auto Colliders

**Asked:** Reserve locked collision parts and show when a proposed scene exceeds its limits.

**Added (task 0951, ADR 0196)**
- Count shapes and estimate relative simulation work separately. Reserve locks across the scene before allocating whole groups in owner order. Report both overages without editing the preview.

**Checked:** A Python reference model checked 46,875 combinations of locks and limits. Native budget and editor checks pending Hub integration. Simulation units are estimates.

<!-- docs/ARCHITECTURE.md -->
after: | `ColliderComponent`
| `allocate_scene_budget` (`scene/ac123/budget.cpp`) | Reserve locks first and admit a complete proposed scene only when shape and simulation limits both fit. | Auto Colliders preview and apply | task 0951 |
