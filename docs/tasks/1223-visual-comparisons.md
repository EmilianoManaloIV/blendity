# 1223: Visual comparisons

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 068 belongs to visualgit.
- **Requirements:** R-01, R-07, Q-03 through Q-06
- **Decisions:** Apply ADR 0169 and ADR 0123. Record any new architectural decision before implementation.
- **Implementation:** visualgit worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Preview mesh silhouettes, materials, images and scene differences side by side. Label unavailable previews and preserve original files.

## Scope

Plan 068 covers visual comparisons. Coordinate with 025 Slot identity, 057 Repository inventory. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/visualgit`, `src/editor/version_control.cpp`, `src/editor/version_control.h`, `tests/artist126/visualgit`, `stress/artist126/visualgit`, `tools/artist126/visualgit_checks`. Use only the relevant subset.

## Acceptance criteria

1. Preview mesh silhouettes, materials, images and scene differences side by side. Label unavailable previews and preserve original files.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

a126_visualgit_preview.h and .cpp. Compare bounded in-memory OBJ, material, image and scene fixtures and missing/malformed data. Use the existing worker in version_control.cpp and read-only blob access. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1223-visual-comparisons.md with the relevant guide changes under ADR 0123.

## Outcome

Clang C++17 checked version_control.cpp. A linked project_git::execute fixture with the requested Diff hunk returned HEAD, index and working bytes for a partially staged OBJ and preserved MM. Git owner incorporated the hunk. See the visualgit handoff for independent review and joined checks.


### Implementation evidence

The CPU preview accepts at most 8 MiB per version and returns 32 × 32 pixels or an unavailable reason. OBJ compares projected face silhouettes. Blendity materials show base color and opacity, MTL shows diffuse swatches, and a native scene shows object locations and facing markers derived from saved transforms. Image previews support bounded PNG, BMP and TGA and use bounded JPEG when that codec is available. Compressed scenes require the existing Zstandard codec. The preview only reads supplied bytes and does not resolve referenced assets. Joined editor and platform verification remains with the workstream and Hub.

Dependency-free Windows MSVC 14.51 smoke test passed all 17 assertions across OBJ, materials, scene transforms, PNG, BMP, TGA, malformed data and the byte cap. Fixture and output are in the worktree under build/preview1223/smoke.cpp and smoke.log. Fragment validation passed with py tools/dev/changelog.py check.
