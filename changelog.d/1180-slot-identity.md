## 2026-12-25 (round 1180): Stable Live Link material keys

**Asked** Keep identical-looking materials distinct when artist edits move them between slots.

**Changed (task 1180, ADR 0212)**
- Recover a source material's wire key after Undo or reload when exactly one expired record matches its persistent identity.
- Keep live shared materials on a single key. Allocate fresh keys for unidentified or conflicting replacement materials.

**Checked** Focused slot binding checks cover same-name slot swaps, shared materials, replacement after Undo, renamed display text and conflicting or absent identities. Joined editor and receiver verification is pending.

<!-- README -->
after:   MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Live Link keeps distinct source material identities when identical-looking materials change slots.

<!-- docs/USABILITY.md -->
after: | A painted or procedural texture never reached the engines
| Replacing a same-name material could recover another material's Live Link key. | A replacement with a unique persistent identity recovers its own key. |

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| `bind_material_key` and `unique_expired_key` | `src/editor/artist126/material/a126_material_slots.h` | Bind each source to its Live Link wire key and recover it from an unambiguous persistent identity (task 1180). |
