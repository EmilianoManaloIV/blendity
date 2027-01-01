## 2026-12-28 (round 1487): Keep engine references out of Live Link sends

**Asked:** Show engine geometry in Blendity without sending copies or automatic colliders back to a bridge.

**Changed (task 1487)**
- Filter marked owners and managed trigger children before Live Link builds a snapshot, compares edits or sends a recovery inventory. The sender still validates scene membership and sends ordinary objects with the same name.

**Checked:** Added inventory and loopback cases for sync, edits, deletion, Undo and reconnect. The Hub will run them on the joined build after wiring the reference marker and editor deletion journal.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets
  Live Link keeps engine references and their generated trigger boxes local to Blendity (round 1487).

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps
| A linked engine could receive its reference geometry as another mesh. (round 1487) | Live Link skips engine references and their managed trigger boxes when sending scene objects. |

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `reference_exclusion::excluded`, `inventory` (`scene/reference_exclusion.*`) | Keep reference owners and managed trigger children out of Live Link snapshots and recovery inventories. | No built-in equivalent | Live Link bridges (round 1487) |
