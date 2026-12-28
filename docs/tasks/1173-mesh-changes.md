# 1173: Mesh changes

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 018 belongs to mesh.
- **Requirements:** R-02, R-04, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** mesh worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Send positions alone for stable topology. Force a full replacement after changes to indices, seams or face assignments. Compare against a clean import.

## Scope

Plan 018 covers mesh changes. Coordinate with 017 Mesh identity. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/mesh`, `tests/artist126/mesh`, `stress/artist126/mesh`, `tools/artist126/mesh_checks`. Use only the relevant subset.

## Acceptance criteria

1. Send positions alone for stable topology. Force a full replacement after changes to indices, seams or face assignments. Compare against a clean import.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Sender implementation and evidence

Compare actual mesh layout including face ranges, corner indices, material slots and seam data before reusing a position stream. Check same-count topology swaps and invalid edits against a fresh snapshot. Use src/editor/artist126/mesh/a126_mesh_*.h and .cpp with tests/artist126/mesh/a126_mesh_*.cpp. Route livelink.cpp wiring through Hub. Keep the existing GLB and deform protocol per ADR 0055. Hub verifies four-editor matrix and latency on joined binaries.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1173-mesh-changes.md with the relevant guide changes under ADR 0123.

## Outcome

Implemented in `a126_mesh_changes.*`. `Layout` compares actual face ranges, corner indices, material and shading assignments, seams and visible attributes. `valid_geometry` rejects invalid face ranges, out-of-range indices and nonfinite positions before the baseline advances.

Windows Clang C++17 syntax compilation passed for all four sender modules with -Wall -Wextra -Werror. The independent mesh suite passed 297 checks in 19 focused Windows cases. The isolated harness used the production mesh and GLB exporter, the material factory body from material.cpp and fail-fast linkage for unrelated dependencies. No fallback executed. Review and joined verification are tracked in the Hub return for mesh. Four-editor acceptance is outstanding.
