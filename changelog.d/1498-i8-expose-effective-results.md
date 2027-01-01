## 2026-12-28 (round 1498): Compare export preferences with encoded results

**Asked:** Show artists which texture and lightmap settings took effect and let them restore inheritance one field at a time.

**Added (task 1498, ADR 0223)**
- Compare inherited and requested settings with output dimensions, format and compression. Show fallback or refusal details and keep missing results unknown.
- Show transfer payload bytes separately from an estimate for uncompressed base-level image memory. Label the assumed pixel format.

- Choose Quest, standalone VR or mobile at creation and switch project targets in the Inspector. Show the active target recommendation, per-peer results and refusals. Label transport queueing separately from atlas application receipts.

**Checked:** Static checks only. The Hub still needs to register and run export_results and editor on Windows and Linux and verify the connected settings and export views.

<!-- README -->
after:   model, face-corner paint that survives mesh editing, and texture baking.
- **Export preferences** compare inherited and requested settings with the encoded texture or lightmap and let you restore inheritance for one field at a time.

<!-- docs/USABILITY.md -->
after: | Undo after Duplicate or Delete lost the object selection.
| A smaller transfer could look like a saving in GPU memory. | Export results show payload bytes separately from a base-level memory estimate and identify the assumed pixel format (round 1498). |

<!-- docs/ARCHITECTURE.md -->
after: | `src/texture/`: `ProceduralTexture`
| `export_results::draw` (`src/editor/export_results.cpp`) | Displays per-field export results and clears individual overrides. The caller owns persistence and revision checks (round 1498). | ADR 0223 |
