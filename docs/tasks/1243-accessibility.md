# 1243: Accessibility

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 088 belongs to interface.
- **Requirements:** R-01, R-02, R-07, Q-03 through Q-06
- **Decisions:** Extend ADR 0027 workspace presentation and ADR 0123 documentation. Record any new architectural decision before implementation.
- **Implementation:** interface worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Verify both interface modes with pointer and keyboard, narrow panels, high DPI and five themes. Preserve shortcuts, focus, readable contrast and recovery actions.

## Scope

Plan 088 covers accessibility. Coordinate with 074 Inspector picker, 082 Workspaces, 083 Modeling toolbar, 084 Command search, 086 Snapping, 087 Editor simplification. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/interface`, `tests/artist126/interface`, `stress/artist126/interface`, `tools/artist126/interface_checks`. Use only the relevant subset.

## Acceptance criteria

1. Verify both interface modes with pointer and keyboard, narrow panels, high DPI and five themes. Preserve shortcuts, focus, readable contrast and recovery actions.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

4. Implement and check a126_interface_access. Exercise real panel keyboard and pointer routes, stale focus, contrast across five built-in themes, long labels, narrow width, DPI scaling and shortcut pass-through. Check joined modeling, picker and snapping consumers with Hub.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1243-accessibility.md with the relevant guide changes under ADR 0123.

## Outcome

Implemented scoped palette contrast correction in a126_interface_access using native Context focus and panel sizing. Joined theme, DPI and downstream consumer runs are pending.

Focused Clang C++17 syntax check passed. Windows Clang CPU run with the proposed Hub UI patch passed 1638 checks across 1236, 1237, 1242 and 1243. Includes 40 theme, mode, scale and width combinations, a replacement-action focus regression and a native Materials panel resize from 96 to 700 px. The shared stable focus patch in the Hub handoff is required. Joined editor and review evidence belongs in the integration handoff.
