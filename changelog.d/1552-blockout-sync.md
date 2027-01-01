## 2026-12-28 (round 1552): Saved Unity meshes and editable Blockout pivots

**Asked:** Update the original Unity mesh after saving an editable Blockout, center joined objects and keep crash reports when retiring prompt tools.

**Fixed (task 1552, ADR 0244)**
- A saved Unity scene can still point to an earlier generated mesh. Reconcile its catalog entry when both assets verify and the replacement is unused. Keep local edits protected and pause when the active pairing changes.
- Join Blockouts defaults to Bounding Box Center. Volume Center accounts for overlapping boxes and reports a fallback when a reliable volume is unavailable.
- Retire AI prompts and their shortcut. Window > Crash Reports and Hub retain local crash history and Copy report.

**Checked:** Isolated Unity 2022.3.22f1 replay reproduced the stale mesh and verified two updates on the original GUID plus an unchanged save. The quick merge sweep joined 36 of 36 pairs with no invalid results, moved pieces or new overlaps. It uses --merge because editable joins replace scene references. See the task record for additional evidence.

<!-- README -->
after: - **Block out** rooms and buildings
  editable joins with bounding box or volume pivots,

<!-- docs/USABILITY.md -->
after: | Laying out rooms meant a box
| An earlier saved Unity scene could retain stale geometry after a replacement. (round 1552) | Live Link restores the verified mesh binding while preserving Unity edits. |

<!-- docs/ARCHITECTURE.md -->
after: | `blockout::build`, `Piece`
| `center_blockout_join`, `land_section_colliders` (`scene/blockout_sections.cpp`) | Place a joined pivot without moving its surfaces and refresh section collision after successful rebuilds. | ADR 0244 |
