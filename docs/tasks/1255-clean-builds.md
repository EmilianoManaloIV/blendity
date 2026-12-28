# 1255: Clean builds

- **Status:** in review (discovery only, joined builds pending)
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 100 belongs to hub.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** hub worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Build Windows full and lightweight editors, supported macOS and Linux builds, and all four bridge packages from pinned sources. Verify discovery, IDs and hashes.

## Scope

Plan 100 covers clean builds. Coordinate with 098 Feature freeze. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/livelink.cpp`, `src/editor/livelink.h`, `src/editor/livelink_window.cpp`, `src/editor/editor.cpp`, `src/editor/editor.h`, `src/editor/panels.cpp`, `src/editor/editor_commands.cpp`, `src/editor/artist126/hub`, `tools/artist126/hub`, `tests/test_main.cpp`, `tools/dev/test_shards.py`, `CMakeLists.txt`, `build.bat`, `build.sh`, `VERSION`, `tests/artist126/hub`, `stress/artist126/hub`. Use only the relevant subset.

## Acceptance criteria

1. Build Windows full and lightweight editors, supported macOS and Linux builds, and all four bridge packages from pinned sources. Verify discovery, IDs and hashes.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1255-clean-builds.md with the relevant guide changes under ADR 0123.

## Outcome

Discovery changes are under review on base `727fe12adfed8370659e21271e9b94654251219c`. Hub approved including `tools/dev/test_shards.py` so sanitizer CI picks up each owner. Independent testing and review are pending.

- `py tools/artist126/hub/build/test_discovery.py` passed in a Windows x64 VS 18 developer shell with MSVC and separately with CMake on PATH and CXX=clang++. The fixture executes the discovery sections of cmd, Git Bash and CMake in a temporary tree, compares ordered lists and shard coverage, compiles and runs the registration macro with two owners, checks for a linker error on a missing entry point and removes a provider. Git Bash here does not establish Linux or macOS build success.
- `py tools/dev/test_shards.py --self-test` reported zero failures. `py tools/dev/test_shards.py --check` reported 141 groups across six shards, once each, before joining worker providers.

### Freeze inputs and remaining verification

The approved plan covers local scratch builds. Hub schedules clean builds after plan item 098 (Feature freeze) pins the integration SHA. Record that SHA, VERSION, compiler and SDK versions, dependency bundle IDs and hashes, bridge source revisions and target editor versions. Use separate empty output trees, unset BLENDITY_INCREMENTAL and run Windows release all with the verified library bundle and with BLENDITY_NO_LIBS=1. Run the supported Linux and macOS release builds and package each bridge from the pinned checkout. Compare the executable group list using `py tools/dev/test_shards.py --check --binary PATH`. Run the joined groups and editor in scratch projects. Record stress coverage, package contents, build IDs, SHA-256 digests and bridge discovery results against the freeze inventory. Hold mismatched artifacts and rebuild from verified inputs. Live deployment and release need separate approval.

## Build discovery before integration
Register optional src/{editor,image,texture}/artist126/OWNER/a126_*.cpp sources, tests/artist126/OWNER/a126_*.cpp with global test_a126_OWNER() once per owner, and stress/artist126/OWNER/a126_*.cpp using matching globs for Windows batch, POSIX shell and CMake. Handle an empty tree and many files per owner. Add isolated tests proving enumeration, ordering, uniqueness and actual call registration. Keep existing test groups intact. Include the local approval and inputs needed to verify clean packaging at freeze. The final verification uses the joined commit, not an intermediate implementation build.
Independent discovery_tests exercised 36 owner names, 360 files and removal in isolation. discovery_review found no discovery blocker. Verify each provider defines its aggregate runner at join. These checks cover discovery only.
