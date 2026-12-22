# 0966: Auto Collider build and test registration

- **Status:** in review
- **Authorization:** Owner approved 0932Ã¢â‚¬â€œ0970 on 2026-12-21. Hub assigned native registration to 0966.
- **Requirements:** C-01, C-02
- **Decisions:** ADR 0133, 0134, 0155
- **Implementation:** assigned registration worker
- **PR:** Hub integration pending

## Goal
Build the Auto Collider modules and run individual native test groups as each dependency-complete task joins.

## Scope
- In scope are native source discovery, test group dispatch and a single stress registration.
- Exclude receiver SDKs, algorithms, benchmark implementation and release work.

## Likely files
CMakeLists.txt, build.bat, build.sh, tests/test_main.cpp, tests/ac123/test_build.cpp and stress/stress_main.cpp.

## Acceptance criteria
1. Include every available scene and editor ac123 translation unit in all native build paths with and without Blender libraries. Preserve existing targets and avoid duplicate object names.
2. Each present tests/ac123/test_NAME.cpp runs through one ac123_NAME group. Existing groups remain selectable. Missing future rounds cause no unresolved calls.
3. Include 0968 stress once when present. Incremental builds track additions and removals.

## Tests and checks to run
Check source and group coverage against the task register and probe partial and complete inventories. Hub runs full and dependency-free links, lists groups, runs ac123 groups and editor on Windows and Linux, and exercises the stress section in its reserved window.

## Risks and edge cases
Flat Windows object names collide with existing jobs, export, budget and test sources. Optional providers may appear after the first build. Keep SDK switches unchanged.

Integrate 0966 and 0968 together before running a full studio_stress.py sweep. The script reads the static registry and explicitly selects every section. A partial build links and supports ordinary runs but a requested ac123 section without its provider must fail visibly. Use the 0968 fixture and reserve a Hub timing window for full sweeps.

## Documentation to update
changelog.d/0966-build.md

## Outcome
Git Bash syntax passed. An isolated Bash source inventory probe matched 0, 3, 61, 60 and 0 optional files in sequence. The planned 31 groups match the task register. Independent inventory checks passed for Windows response files, shell lists and CMake globs. The stress inventory reads 68 unique sections including ac123 once. Explicit selection without its provider reports unavailable and fails. The CI shard check fails on missing ac123 entries in tools/dev/test_shards.py, routed to the Hub outside this assignment. Joined full and dependency-free links, group runs and stress remain with the Hub.
