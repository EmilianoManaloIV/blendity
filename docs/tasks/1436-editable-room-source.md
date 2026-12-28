# 1436: Anchor editable room evidence to source

- **Status:** in review
- **Authorization:** Hub assignment for 1252 and 1253 after the independent e9ae rerun.
- **Requirements:** R-01, R-06, Q-03, Q-05
- **Decisions:** ADR 0123. No new dependency or transport.
- **Implementation:** implementer, test-engineer and code-reviewer in sequence.
- **PR:** Hub integration pending

## Goal
Catch a shared editable-room export error even if clean import and observed frames agree.

## Scope
Constrain only the patterned-room editable-blockout scenario. Keep its original room 10 at identity through the phases, using a material parameter edit that preserves IDs and UVs. Preserve other scenario contracts including intentionally constant UVs. No native trial or application builds.

## Likely files
tools/artist126/fidelity/mesh.py and mesh.md, tests/artist126/fidelity/test_mesh.py and changelog.d/1436-editable-room-source.md.

## Acceptance criteria
1. Independently check both sides of every phase against trusted room 10 source faces 0–21, slot sequence 3 x6, 0, 2, 1 x4, 4 x10, and material IDs from renderer [0,1,2,3,4,-1]. Normalize source IDs as decimal strings. Require face 7 Office Ceiling UV0 (-X,+Z) at actual corner positions and source UV0 across the room. Prevent omitted, collapsed, relabeled or duplicated face evidence. Preserve valid equivalent triangulations.
2. Update the deterministic fixture. Reject wrong material, slot, UV sign/scale, collapsed UVs, matching bad geometry on both sides and missing faces even in simultaneous sessions. Check a legitimate constant UV case outside this scenario.
3. Document the source contract, tolerance, migration from weaker captures and remaining native verification. Never infer proof of a live transfer from fixture results.

## Tests and checks to run
py -B -m unittest discover -s tests/artist126/fidelity, py -B tools/dev/changelog.py check and git diff --check. Focused CPU only.

## Risks and edge cases
Do not trust a capture-supplied mapping. Keep winding and UVs bound to positions through ordering changes. Include concave stair faces. Avoid global restrictions on untextured geometry.

## Documentation to update
Capture schema and tools README fold via the matching fragment.

## Outcome
The checker now reads the editable cache in examples/artist126/room/room.scene and checks both sides of all five phases. The 629-row synthetic matrix passed. Independent tests and review are pending. Native evidence remains outstanding.
