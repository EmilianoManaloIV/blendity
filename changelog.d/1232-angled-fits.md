## 2026-12-25 (round 1232): Angled Auto Collider fits

**Asked:** Follow sloping solids with rotated boxes and keep openings clear.

**Added (task 1232, ADR 0202)**

- Fit closed rectangular shells as owner-local boxes, with one part per shell. Check the world transform and marked clearance after applying padding.

**Checked:** Strict C++17 syntax check with Clang. Fixture and joined-editor checks pending.

<!-- README -->
after: - **Inspect Auto Colliders** in the Scene view
Fit closed rectangular slopes, roof panels and ramps with rotated boxes (round 1232).

<!-- docs/USABILITY.md -->
after: | A single box closes a doorway.
| A sloping panel needs a collider that follows its pitch. | Generate an Advanced Preview and check the rotated boxes and clearances in Collision view. |

<!-- docs/ARCHITECTURE.md -->
after: `scene/ac123/fit.cpp` compares detached candidates
`editor/artist126/physics/a126_physics_angles.cpp` supplies rectangular shell candidates in owner-local space. Fit orchestration checks current openings, refit identities and route clearance before a candidate is ready to apply.
