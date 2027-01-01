## 2026-12-31 (round 1642): Protect decal output during edits and recovery

**Asked** Check complex surfaces, damaged inputs, layered decals and the saved result.

**Fixed** Foreground surfaces with unusable UVs or steep angles now occlude the surfaces behind them. Decals retain the previous material while an image is missing or a fallback is awaiting approval. Stored layer references let the editor remove a top layer when the image underneath is missing. Legacy scenes can keep their explicitly targeted bake. The editor settles preview animation before generating the saved decal.

**Changed** New UV decals offer a preview of the wrapped fallback, Pause and Skip. Changing the set of fallback hosts invalidates approval. Texture generation verifies temporary files before publishing and reuses verified hashes during the same synchronous pass.

**Checked** See the audit record in docs/tasks/1642-decal-audit.md for measured results and limitations.

<!-- README -->
append:
In a UV decal's Inspector, review the affected surfaces and approve a wrapped fallback, pause placement or skip incompatible surfaces.

<!-- docs/USABILITY.md -->
append:
| A mark appeared behind a curved wall | First-hit projection now respects steep foreground faces and incompatible UVs. |

<!-- docs/ARCHITECTURE.md -->
append:
DecalBase stores contributing layer IDs and intermediate material references for recovery. The saved projector remains separate from its transient pose.
