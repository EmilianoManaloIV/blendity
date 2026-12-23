# 1123: Build discovery and test registration

- **Status:** approved for dispatch
- **Authorization:** owner-approved 1.2.5 plan, Hub brief 1123 at 439a18a3
- **Requirements:** Q-03. Build-only work leaves R-01, R-06, R-07 and Q-04 through Q-06 unchanged.
- **Decisions:** ADR 0123 and ADR 0134, following the existing VG124 registration pattern
- **Implementation:** implementer
- **PR:** Hub integration pending

## Goal
Compile every assigned Live Link module and expose each numbered suite exactly once in the runner and sanitizer shards.

## Scope
- In: optional scene and editor providers and numbered unit tests, joined inventory validation.
- Out: editor behaviour, packaging and changes to existing stress suites. No new stress provider in the dispatch inventory.

## Likely files
- CMakeLists.txt (Hub scope extension for parity), build.bat, build.sh, tests/test_main.cpp, tools/dev/test_shards.py, tools/ll125/build/

## Acceptance criteria
1. Empty and partial stacks build without references to absent providers. Full and lightweight builds enumerate each present ll125_NNNN once.
2. Joined audit catches missing and unexpected sources, duplicate runner names and unregistered tests.
3. Removing a suite drops its entry on rebuild. Existing tests and stress targets remain available.

## Tests and checks to run
- Isolated inventory fixtures for success, omission, duplicate and removal. Run shard self-test and shell syntax check.
- Hub runs clean Windows full/lightweight, Linux, macOS and sanitizer builds, binary shard checks, Live Link, Editor and applicable stress regressions per plan.md and checks.md.

## Risks and edge cases
MSVC object collisions, stale generated includes and skipped optional sources. Keep registration outside the frame path.

## Documentation to update
changelog.d/1123-build-discovery-and-test-registration.md and owner example in tools/ll125/build/.

## Outcome
Joined qualification pending.

## Joined adapter inventory

Register the additional bake and asset adapters as production translation units. Verify discovery rejects omissions and does not create duplicate test groups.
