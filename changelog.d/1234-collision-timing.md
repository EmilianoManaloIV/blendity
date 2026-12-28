## 2026-12-25 (round 1234): Collision timing

**Asked:** Control when collision follows geometry edits, with prompt pose updates and clearance when a collider is disabled or removed.

**Added (task 1234, ADR 0242)**

- Adaptive updates fitted primitives during accurate edits and waits until the edit ends to propose a new compound.
- Continuous can propose a fit during accurate edits. Manual marks out-of-date fitted shapes and provides a Regenerate action. Compound changes still go through preview and Apply.
- A simplified display preview cannot start a collision fit. Disabled and removed collider revisions retire pending work.

**Checked:** Strict C++17 syntax check for the timing state with Clang. 259 independent scheduler checks passed. Joined editor checks pending.

<!-- README -->
after: - **Inspect Auto Colliders** in the Scene view
Choose Adaptive, Continuous or Manual collision timing for an existing collider (round 1234).

<!-- docs/USABILITY.md -->
after: | A single box closes a doorway.
| Collision needs to follow edits on a different schedule from the displayed mesh. | Choose collision timing on the collider. In Manual, choose Regenerate when the shape is out of date. Review a compound preview before applying it. |

<!-- docs/ARCHITECTURE.md -->
after: | `editor/ac123/overlay.cpp`
| `CollisionTimingState` (`editor/artist126/physics/a126_physics_timing.*`) | Gates requests by validated owner generation and evaluated geometry revision (round 1234, ADR 0242) | Collider edit scheduling |
