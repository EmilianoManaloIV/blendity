## 2026-12-28 (round 1509): Keep compatible edits on a converted room

**Asked:** Keep a hand-beveled frame when resizing a room and let the artist decline a conflicting rebuild.

**Changed (task 1509, ADRs 0128 and 0129)**
- Match generated faces by piece, side and oriented corner loop. Carry the edited mesh and its layers through a compatible resize. Require intact matching faces on moving planes.
- Keep the existing mesh for ambiguous edits or missing conversion history. Preview the replacement and reject approval if either mesh changed during review.
- Refuse incomplete conversions and replacements. Preserve artist material overrides for retained source slots and remap new paint on explicit replacement.

**Checked:** Ten focused tests prepared. Joined Windows, Linux, editor and blockout stress checks await Hub scheduling.

<!-- README -->
after: stairs, arches and columns; SketchUp-style drawing and Push/Pull.
  Compatible edits on a converted room follow resizes. Review conflicts before replacing the mesh.

<!-- docs/USABILITY.md -->
after: | Laying out rooms meant a box and a slightly smaller hollow
| Resizing a converted room could cost a hand-beveled opening. (round 1509) | Compatible resizes keep the bevel. Review the proposed rebuild and cancel to keep the current mesh. |

<!-- docs/ARCHITECTURE.md -->
after: | `blockout::build`, `Piece`
| `blockout_reapply::Session` (`scene/blockout_reapply.*`) | Holds the last accepted generated mesh and origins by conversion pair. Matches oriented loops and checks the edited mesh before moving points. Approval rechecks both preview inputs. | ADRs 0128 and 0129 |
