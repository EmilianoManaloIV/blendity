# 1178: Final updates

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 023 belongs to mesh.
- **Requirements:** R-02, R-04, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** mesh worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Send a complete final revision on release, cancel, Undo and Redo. Verify geometry, UVs and material references converge after a reconnect.

## Scope

Plan 023 covers final updates. Coordinate with 018 Mesh changes, 019 UV channels, 022 Geometry previews. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/mesh`, `tests/artist126/mesh`, `stress/artist126/mesh`, `tools/artist126/mesh_checks`. Use only the relevant subset.

## Acceptance criteria

1. Send a complete final revision on release, cancel, Undo and Redo. Verify geometry, UVs and material references converge after a reconnect.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Sender implementation and evidence

Force full on release, cancel, Undo, Redo and reconnect even with unchanged stamps. Check restored source, late previews, retry and independent object state. Use src/editor/artist126/mesh/a126_mesh_*.h and .cpp with tests/artist126/mesh/a126_mesh_*.cpp. Route livelink.cpp wiring through Hub. Keep the existing GLB and deform protocol per ADR 0055. Hub verifies four-editor matrix and latency on joined binaries.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1178-final-updates.md with the relevant guide changes under ADR 0123.

## Outcome

Implemented in `a126_mesh_updates.*`. `update` requires Full on Release, Cancel, Undo, Redo and Reconnect, leaving the prior baseline intact on invalid input. `invalidate` clears a baseline after delivery failure or deletion.

Windows Clang C++17 syntax compilation passed for all four sender modules with -Wall -Wextra -Werror. The independent mesh suite passed 297 checks in 19 focused Windows cases. The isolated harness used the production mesh and GLB exporter, the material factory body from material.cpp and fail-fast linkage for unrelated dependencies. No fallback executed. Review and joined verification are tracked in the Hub return for mesh. Four-editor acceptance is outstanding.
