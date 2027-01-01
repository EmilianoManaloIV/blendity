## 2026-12-28 (round 1510): Combine editable Blockouts as a Compound

**Asked:** Move two rooms and a hall together while keeping each editable.

**Added (task 1510, ADRs 0129 and 0206)**
- Select whole Blockouts and run `blockout join --compound`. The new group keeps each owner, its editable pieces and its material inheritance. Touching neighbors stay outside. Undo restores the original hierarchy.
- Mixed parents contribute transform frames so rotated rooms under uneven scale keep their shape.

- Choose Compound, Boolean Union or Smart Combine in the Inspector. Union runs on a worker and leaves the originals active on refusal. Preview and adjust each shared wall before applying Smart Combine.

**Checked:** Added headless Inspector, cancellation, invalid opening, Union, undo and selection refusal cases. Native execution awaits the coordinated build.

<!-- README -->
after: Bend individual Blockout pieces along a path with the Curve modifier.
  Combine selected Blockouts as a Compound to move them together and keep editing each room independently.

<!-- docs/USABILITY.md -->
after: | Laying out rooms meant a box and a slightly smaller hollow
| Joining rooms could absorb touching neighbors or replace the original owners. (round 1510) | Select whole Blockouts and run `blockout join --compound` to group just those owners. |

<!-- docs/ARCHITECTURE.md -->
after: | `blockout_snapshot`, `blockout_snapshot_hash`, `blockout_piece_objects`
| `blockout_combine_selection`, `blockout_compound` (`scene/blockout_compound.cpp`) | Validate explicitly selected owner IDs and group the intact objects under their common ancestor. | Preserves materials, transforms and individual mesh identities. |
