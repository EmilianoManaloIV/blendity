## 2026-12-28 (round 1486): Update engine references in place

**Asked:** Keep one reference per engine placement across moves, mesh replacements and reconnects.

**Changed (task 1486, ADR 0221)**
- Apply extracted geometry to a neutral scene object and check its placement before reuse. Bake shear into a private mesh when a local transform cannot preserve the shape.
- Protect reference subtrees from local Duplicate and Delete. Keep other references syncing when an older scene contains a missing or ambiguous binding.
- Keep a revision journal per placement. Reject stale deliveries and retain deletion history through local recovery.
- Receive bounded inventories on paired connections, save placement checkpoints with the scene and expose project filters and recovery in Live Link.

**Checked:** Shared wiring patch and protocol sizing checks passed. Added reference application tests for moves, replacement, reconnect, shared geometry, failed updates and recovery. Joined native execution awaits Hub coordination.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
Engine references keep the same scene object when their source moves or changes mesh. Live Link provides filters and recovery for confirmed deletions (round 1486).

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps
| A repeated source delivery could create a second reference or replace a newer edit. | Engine placements update in place and ignore stale or repeated revisions (round 1486). |

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| `reference_apply::References` (`scene/reference_apply.*`) | Apply evaluated engine geometry to a marked scene root and retain a revision checkpoint per placement through `editor/reference_session.*` (round 1486) | Engine instance identity | ADR 0221 |
