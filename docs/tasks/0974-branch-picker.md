# 0974: Search and choose a project branch

- **Status:** in review
- **Authorization:** Hub assigned the owner's CLion-style branch picker after #552.
- **Requirements:** R-01, R-07, Q-06
- **Decisions:** ADR 0169, ADR 0180, ADR 0123

## Goal and scope

Let artists find a local branch or an origin tracking branch without copying names from Git output. Use the 0973 typed status snapshot and the Version Control worker's existing review path. No extra Git process during frame rendering, automatic fetch, checkout, or changes to core operations.

## Acceptance criteria

1. Provide a status bar entry leading to project Git. Respect the job tray, narrow layouts and review state.
2. Show current branch, collapsible local and origin groups, case-insensitive filtering and bounded navigation. Distinguish current, unavailable and conflicting refs. Preserve raw branch names for review.
3. Choosing an eligible row opens a review for switching. Creation from HEAD is separate. Keep all existing dirty document, snapshot, confirmation and collaboration safeguards.
4. Exercise both group paths, filtering, current and unavailable rows, branch creation and dirty-review boundaries with the injected Git worker. Project changes clear picker state.

## Implementation and verification

Own src/editor/branch_picker.cpp, the picker state in version_control.h, declarations in editor.h and the status bar call in editor.cpp. Hub wires the shared panel to the callback. Add panel tests in tests/test_version_control.cpp and a changelog fragment. Hub runs the joined version_control tests and integration review on Windows and Linux. Check the fragment before handoff.
