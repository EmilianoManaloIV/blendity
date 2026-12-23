# 1013: Build and test registration

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Register optional volume files, focused tests, stress runs and bridge jobs on supported builds. Keep all shared lists under one owner.

## Scope

Own Build and test registration within Data and runtime. Start inputs from none. Additional acceptance inputs from none. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- build.bat
- build.sh
- CMakeLists.txt
- tests/test_main.cpp
- stress/stress_main.cpp
- .github/workflows/volumes.yml
- tests/vg124/test_1013.cpp
- docs/tasks/1013-build-and-test-registration.md
- changelog.d/1013-build-and-test-registration.md

## Acceptance criteria

1. Build with feature slices absent and present. Verify test discovery, dependency-free support, CI selection and clean package inputs.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Data and runtime acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and review plan

Generate the final runner rows from numbered providers at build time. Give each MSVC wrapper a directory prefix and keep all generated files under build output. Discover scene, editor and render modules, journey, baked and accessibility helpers and optional stress sources. Require explicit stress selection and propagate failures. Run dependency-free receiver packaging checks in CI. Hub owns the companion sanitizer shard list change in tools/dev/test_shards.py.

Check missing and present providers, equal basenames across directories, helper isolation, unknown groups and exact runner counts. Inspect Windows response files and POSIX source lists, configure CMake without external libraries where available and verify generated selection with scratch fixtures. No scene serialization changes. Independent test engineer and code reviewer report separately. Hub runs joined binaries, legacy scenes, packaged inputs and hosted checks.
