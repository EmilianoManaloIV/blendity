# 1245: Mesh and material acceptance

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 090 belongs to fidelity.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0123 for changelog fragments.
- **Implementation:** fidelity worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Check all four receivers independently and together. Compare final geometry, rendered pixels and slot identities after edits, save, reconnect and restart.

## Scope

Plan 090 covers mesh and material acceptance. Coordinate with 008 First integration, 023 Final updates, 032 Rendered comparison, 049 Unity scene bridge, 051 Unreal scene bridge, 053 Godot scene bridge, 055 Blender scene bridge, 089 Test infrastructure. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`tools/artist126/fidelity`, `tests/artist126/fidelity`, `stress/artist126/fidelity`, `tools/artist126/fidelity_checks`. Use only the relevant subset.

## Acceptance criteria

1. Check all four receivers independently and together. Compare final geometry, rendered pixels and slot identities after edits, save, reconnect and restart.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

4. Read-only python tools/artist126/fidelity/mesh.py capture.json checks independent and simultaneous Unity, Unreal, Godot and Blender sessions against a clean patterned-room import. Compare world triangles with winding, split normals, both corner UVs, face/slot/material identity, unchanged source hashes, exact final revisions, matched displayed RGBA samples and distinct flat control after edit, save, reconnect and restart. Cover ceiling-only change, wall drag, late bake after Undo, moved light and matrix geometry/renderer variants. Reject missing rows, nonfinite data and stale previews. Document schema and limits. Test with test_mesh.py.

## Tests and checks to run

Run python -B -m unittest discover -s tests/artist126/fidelity. Synthetic tests establish checker behavior only.

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1245-mesh-and-material-acceptance.md with the relevant guide changes under ADR 0123.

## Outcome

Independent checker tests exposed cumulative position drift across persistence phases. Direct comparisons now reject it. Independent review exposed divergent simultaneous world geometry and repeated frame coordinates. The reviewer approved tree f003768d after both fixes. All 20 focused tests passed on Windows. Hub records the resulting commit and outstanding joined checks in the pass handoff.


Implemented capture v1 in tools/artist126/fidelity/mesh.py. The schema and native receipt requirements are in tools/artist126/fidelity/mesh.md. The generated 629-row synthetic capture passes locally with the Python launcher. Native editor, GPU and joined capture checks remain with the Hub.
