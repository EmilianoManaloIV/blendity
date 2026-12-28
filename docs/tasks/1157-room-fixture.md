# 1157: Room fixture

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 002 belongs to room.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0111 (native scene records), ADR 0129 (editable Blockout pieces), ADR 0123 (changelog fragments).
- **Implementation:** room worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Build a public test room with a patterned ceiling, shared wall maps, editable and baked copies, a handmade mesh and a stale blank slot. Record expected faces and pixels.

## Scope

Plan 002 covers room fixture. Supply the example to rounds 1163, 1180, 1232 and 1244. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`tools/artist126/room`, `examples/artist126`, `tests/artist126/room`, `stress/artist126/room`, `tools/artist126/room_checks`. Use only the relevant subset.

## Acceptance criteria

1. Build a public test room with a patterned ceiling, shared wall maps, editable and baked copies, a handmade mesh and a stale blank slot. Record expected faces and pixels.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

### Reproduction contract

Run python -B tools/artist126/room/a126_room_fixture.py prepare NEW_DIRECTORY
and verify DIRECTORY with Python 3 standard library only. Generate a native room.scene,
synthetic PNG maps and room.json version 1. Include a deletable staircase and make the
handmade mesh a ramp for downstream checks. Use Office Ceiling, distinct same-basename
maps, shared wall references and a stale empty slot. Document editable and baked
geometry, expected face indices and slot assignments, orientation-sensitive texels and
a repeatable camera comparison in examples/artist126/README.md. Compare independent
fresh generations, check real serialized records, fail on missing/corrupt resources and
refuse existing destinations without modifying them. Use unittest discovery under
tests/artist126/room. Hub owns joined editor, native reopen, transfer and render checks.
Check in a generated example under examples/artist126/room with byte-preserving
attributes. The native test a126_room_native.cpp must exercise the actual scene
reader and save/reload path against that example. Hub links and runs the entry.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1157-room-fixture.md with the relevant guide changes under ADR 0123.

## Outcome

The Hub handoff records the candidate revision and independent review.

### Implementation and focused evidence

- The generator writes small native text meshes following `src/scene/scene_io.cpp`
  (`save_scene_text` and `load_scene_text`), and project-relative material paths
  resolved by `src/scene/material.cpp` (`resolve_asset_path`) and
  `src/editor/editor.cpp` (`resolve_project_paths`).
- The editable hierarchy and frozen baked mesh follow `Blockout::reflect`,
  `BlockoutBaked::reflect` and `blockout_mesh_hash` in `src/scene/blockout_object.cpp`,
  and `Editor::blockout_bake` in `src/editor/blockout_editor.cpp`.
- Windows focused verification passed all seven checks with
  `py -3 -B -m unittest discover -s tests/artist126/room -v`. These checks compare
  fresh byte-for-byte outputs, inspect native material slots and UVs, read PNG
  markers and exercise missing/corrupt inputs plus an existing destination.
- The [example guide](../../examples/artist126/README.md) records face slots,
  source texels and the two-camera comparison. Native reopen, editor rebuild and
  Undo, captured render, joined Windows/Linux and engine checks remain for Hub
  integration. The independent tester checked both cameras against the serialized mesh and
  rejected a valid wall image substituted for the ceiling. Clang accepted the
  native tests with C++17 syntax checking. No geometry kernel changed.
