# 1246: Asset safety acceptance

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 091 belongs to fidelity.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** fidelity worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Check all deletion modes and branch changes with two scenes, disconnected clients and recovery expiry. Require zero lost local or shared assets.

## Scope

Plan 091 covers asset safety acceptance. Coordinate with 040 Recovery drills, 049 Unity scene bridge, 051 Unreal scene bridge, 053 Godot scene bridge, 055 Blender scene bridge, 064 Branch sync barrier, 089 Test infrastructure. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`tools/artist126/fidelity`, `tests/artist126/fidelity`, `stress/artist126/fidelity`, `tools/artist126/fidelity_checks`. Use only the relevant subset.

## Acceptance criteria

1. Check all deletion modes and branch changes with two scenes, disconnected clients and recovery expiry. Require zero lost local or shared assets.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

4. Read-only python tools/artist126/fidelity/assets.py capture.json checks two-scene inventory and path/hash preservation across all four receivers alone and together. Cover each policy decision, source removal including helpers, Undo, offline and partial snapshots, paused branch diff and explicit sync, legacy ownership, duplicate names/IDs, recovery restore/conflicts, permissions, interruptions and default/custom expiry including last-minute reference and edit checks. Reject missing or contradictory observations. Document schema and limits. Test with test_assets.py.

5. Require the same native candidate gate as round 1245 with --candidate FULL_SHA. Use a deterministic synthetic --fixture, and preserve stable project, branch, scene, destination and owner identity. Require the actual surviving hall/door reference when room/stairs is removed. Observe additions, edits and deletions before releasing paused sync. Verify retained engine metadata as well as bytes.

## Tests and checks to run

Run python -B -m unittest discover -s tests/artist126/fidelity. Synthetic tests establish checker behavior only.

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1246-asset-safety-acceptance.md with the relevant guide changes under ADR 0123.

## Outcome

Implemented the read-only v1 checker and capture schema. The 192-row synthetic fixture passes check(). All 22 asset tests and 20 mesh tests passed locally. Independent testing exposed divergent applied branches. Review caught dangling native bindings and differing deletion revisions before Undo. The independent reviewer approved tree ca642cd0 after all three fixes. Hub retains joined and native verification and records the resulting commit in the pass handoff.
