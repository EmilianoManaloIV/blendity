## 2026-12-25 (round 1185): Delayed texture replacements

**Asked** Delayed texture replacements for Live Link.

**Changed (task 1185)**
- Keep the saved map while previewing a replacement. Reject late deliveries after rename, Undo or a failed attempt. Distinguish full resource paths and color space.

**Checked** The focused material group passed on Windows. Joined editor and receiver checks remain pending.

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| Delayed texture replacements | src/editor/artist126/material/a126_material_maps.h | Keep the saved map while previewing a replacement. Reject late deliveries after rename, Undo or a failed attempt. Distinguish full resource paths and color space. |
