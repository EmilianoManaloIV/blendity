## 2026-12-22 (round 1016): Read Auto Collider trigger contacts after simulation

**Asked:** Keep trigger occupancy stable across sleeping bodies and collider replacement.

**Changed (task 1016, ADRs 0202 and 0204)**
- Read overlapping Rigidbody objects and individual trigger parts after the final Jolt substep. Keep existing layer masks, solid response and cumulative sensor counts.
- Refresh installed shapes when compound data, source geometry or primitive dimensions change.

**Checked:** Focused Clang syntax checks with and without Jolt. Joined runtime checks remain with the Hub.

<!-- docs/ARCHITECTURE.md -->
after: | `ColliderComponent`
| `vg124::physics_trigger_pairs` (`scene/vg124/contacts.h`, `scene/physics_jolt.cpp`) | Sorted end-of-step Rigidbody, owner, trigger part and actor layer snapshot, including sleeping overlaps | Jolt narrow phase and AC2 mutual layer filters | task 1016 |
