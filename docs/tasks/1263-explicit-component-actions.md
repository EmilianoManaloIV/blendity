# 1263: Explicit component actions in existing Inspector fixtures

- **Status:** in review
- **Authorization:** Hub follow-up to the approved 1.2.6 rounds 073–076 under expanded ownership.csv
- **Requirements:** R-01, R-03, Q-03 through Q-06
- **Decisions:** ADR 0202, ADR 0204 and the approved mixed-selection brief
- **Implementation:** components worktree, read-only Inspector bindings in D:/blab/p126/inspector
- **PR:** Hub integration pending

## Goal

Exercise explicit confirmation for modifier copying and explicit Auto Collider setup in the original editor regression suites.

## Scope

Only tests/test_blockout_piece_modifiers.cpp, tests/ac123/test_inspector.cpp, tests/ac123/test_editor.cpp, tests/test_physics.cpp, this specification and changelog.d/1263-explicit-component-actions.md. Hub owns product wiring including Blockout redirect and pending setup guards.

## Acceptance criteria

1. Seed only the source bevel. Click Copy to Selected, check neither target changed, then click Apply to Compatible and keep both prior success checks.
2. Open Auto Colliders for unconfigured selections before Basic, Advanced and batch controls. Assert opt-in changes neither saved shape nor Undo state. Retain redirect, pinned, inactive, moving and baked assertions.
3. Verify a locked trigger beside an eligible mesh stays excluded and the artist can still preview that mesh. Keep Apply and Cancel distinct.

## Tests and checks to run

Check all four units with Windows Clang C++17 and read-only shared editor bindings. Run git diff --check and py tools/dev/changelog.py check. Request joined runtime execution through Hub.

## Risks and edge cases

A changed selection needs a fresh setup. Selecting a completed Blockout through setup must carry the open state forward. Preserve geometry and Undo checks.

## Documentation to update

changelog.d/1263-explicit-component-actions.md.

## Outcome

The Blockout modifier fixture seeds only the source bevel and checks both targets before and after clicking Apply to Compatible. The Auto Collider fixtures explicitly open setup before exercising Basic, Advanced, batch and redirect controls. The mixed-selection fixture checks the lock reason, previews only the eligible mesh and cancels the batch without writing collision data or adding an Undo entry.

Evidence is in the four test files listed under Scope. Windows Clang C++17 syntax checks passed on all four units with a read-only overlay of the Inspector editor.h, the 67271c4f5 settings header and the local component headers. Joined runtime execution requires Hub's selection redirect and pending-preview bindings plus locked-target filtering from requests/components.md v5.
