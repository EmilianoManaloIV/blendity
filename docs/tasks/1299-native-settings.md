# 1299: Native settings regressions

- **Status:** in review
- **Authorization:** Owner-approved 1.2.6 plan, Hub wiring 1299 for task 1161 and its consumers.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0223
- **Implementation:** fixsettings, with independent testing and review
- **PR:** Pending Hub integration

## Goal
Windows users can save and reopen their lighting, deletion policy and other supported choices. Win4 rejected valid choices across three native groups.

## Scope
Repair choice validation in the production store. Preserve defaults, scopes, serialization and stale-write protection. Leave editor wiring and build scripts unchanged.

## Likely files
- `src/editor/artist126/settings/a126_settings_store.cpp`
- `tests/artist126/settings/a126_settings_store.cpp` and existing quality and recoverywire checks

## Acceptance criteria
1. Supported choices across project and local scopes survive save and reload, including all deletion policies and lighting overrides.
2. Empty and unknown choice values fail without changing the saved state.
3. Existing settings, quality and recoverywire checks retain their assertions and pass on the corrected build.

## Tests and checks to run
Reproduce on optimized Windows C++17 and rerun focused CPU checks. Hub verifies the three native groups on the joined executable and handles platform suites. No geometry stress impact.

## Risks and edge cases
Choice storage must stay valid across calls. Avoid accepting padding as an empty choice. Preserve free-form and numeric validators.

## Documentation to update
Add changelog.d/1299-native-settings.md.

## Outcome
Optimized MSVC C++17 reproduced 69 failures in the original 331 settings checks.
With the new regression and identical test objects, the original store failed 75/340 settings,
10/96 quality policy and 5/103 recoverywire checks. The corrected store passed all 539.
See build/1299/{before,comparison,after}.log in the fixsettings worktree.
Hub verification still covers the separate quality scene case, joined executable and other platforms.
