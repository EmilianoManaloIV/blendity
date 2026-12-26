# 1254: Documentation

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 099 belongs to guides.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** [ADR 0123](../decisions/0123-changelog-fragments.md) governs the changelog fragment. No architectural decision is required.
- **Implementation:** guides worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Verify compact in-app guidance, compatibility tables, migration steps, release notes and diagnostics against the candidate. Remove unsupported claims.

## Scope

Plan 099 covers documentation. Coordinate with 098 Feature freeze. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`docs/guides/artist126`, `tests/artist126/guides`, `stress/artist126/guides`, `tools/artist126/guides_checks`. Use only the relevant subset.

## Acceptance criteria

1. Verify compact in-app guidance, compatibility tables, migration steps, release notes and diagnostics against the candidate. Remove unsupported claims.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Exercise docs/guides/artist126/README.md and its local links with Python unittest discovery in tests/artist126/guides. Check all four destination rows, safe cancellation and rollback, diagnostic steps and compact Learn copy. Reject broken local references and unsupported compatibility upgrades on temporary copies. Use the synthetic Office Ceiling scenario from the matrix. Keep release notes conditional until Hub provides 098 revision, UI labels and native and rendered evidence. Submit exact shared Learn wiring to Hub through requests/guides.md. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1254-documentation.md with the relevant guide changes under ADR 0123.

## Outcome

The [candidate guide](../guides/artist126/README.md) includes the Office Ceiling fixture, four destination checks, cancellation, offline rollback, diagnostics and Learn copy. Baseline 727fe12adfed8370659e21271e9b94654251219c supplies the established Live Link labels and console commands in [the Live Link window](../../src/editor/livelink_window.cpp), [bridge install preview](../../src/editor/livelink_install.cpp) and [capture comparison](../../src/editor/ll125/ll125_compare_ui.cpp). Independent test-engineer ran `py -B -m unittest discover -s tests/artist126/guides -v` against this change on 727fe12. Nine checks passed including corrupt link and unsupported status controls. One joined Learn check skipped pending registration. The shared lesson patch passed `git apply --check`. The baseline `py -B tools/ll125/guides/check.py` passed 11 profiles and rejected three invalid copies. Changelog check and fold dry run passed. Independent code-reviewer approved staged tree 16acdc9505dd85b5feda4b13bed56b3e46588e39 for integration after Blender isolation and strict registration fixes. With BLENDITY_REQUIRE_GUIDE_LESSON=1 the isolated branch failed the missing registration as expected. All ten static checks passed with the proposed lesson inserted in memory only. Hub owns Learn wiring and the joined Windows, Linux, native receiver and rendered checks. Task 098 must provide the frozen revision and evidence before compatibility and release signoff.
