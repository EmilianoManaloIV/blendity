# 1355: Select History rows with missing commit metadata

- **Status:** in review
- **Authorization:** Hub assignment git1355 under the approved 1.2.6 visual version control plan.
- **Requirements:** 1.2.6 Git and GitHub, visual version control, History selection.
- **Decisions:** none needed, existing row and full commit identity.
- **Implementation:** project implementer
- **PR:** [#556](https://github.com/EmilianoManaloIV/blendity/pull/556) integration follow-up via Hub

## Goal
Restore selection of Base scene in the History refresh regression. Four hosted logs report a missing button at tests/test_version_control.cpp:76.

## Scope
- In: History graph row titles and tooltips when author or date is absent.
- Out: changing the existing panel regression, general button lookup, Git operations and graph layout.

## Likely files
- src/editor/artist126/branch/a126_branch_history_ui.cpp (draw_history)
- tests/artist126/branch/a126_branch_history.cpp

## Acceptance criteria
1. A row without author and date has the exact short ID, two spaces and subject. Selecting the row uses the full commit ID.
2. Either metadata field can appear alone without extra separators. Preserve populated metadata, merge markers, sanitized text and refs.
3. Keep the event regression intact. Refresh retains selection by ID after reorder and clears it on disappearance without fetching or contacting GitHub.

## Tests and checks to run
- Focused CPU History graph tests, compare against baseline, fragment audit and diff checks. Hub runs the Version Control panel regression and joined editor groups on Windows and Linux.
- Stress is inapplicable to this label change. Keep work bounded to visible rows.

## Risks and edge cases
A separator for an absent field changes exact button lookup. Keep full IDs for distinct rows sharing a prefix.

## Documentation to update
- changelog.d/1355-history-selection.md for the regression correction. No new workflow or architecture.

## Outcome
The original renderer appended four spaces to Base scene. Exact lookup failed before any refresh in four hosted runs. The independent test engineer added label, tooltip and pointer checks. With identical tests, the focused Windows clang-cl runner recorded six label and tooltip failures in 86 checks on 3a89f6bd7 and zero failures in 86 checks after the fix. Full-ID pointer selection passed on both. The runner linked the real graph, UI and canvas with the sRGB portion of display.cpp. See build/1355/before.log and after.log in the assigned worktree.

The original panel regression is unchanged. Hub still needs to run its refresh and no-network assertions in the joined editor and confirm hosted checks. Review and commit evidence will be recorded in C:/blab/p126/returns/git1355.md.
