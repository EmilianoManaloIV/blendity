# 1271: Keep managed triggers out of batch fitting

- **Status:** integration
- **Authorization:** Shared bindings for 073–076 and their 1263 tests.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Keep component eligibility and managed trigger protection consistent with 1262.
- **Implementation:** Hub
- **PR:** Pending

## Goal

Keep setup visible while a batch preview exists. Explicitly identify excluded objects.

## Scope

Apply reviewed v5 bindings to panels.cpp, editor.cpp and lessons.cpp.

## Acceptance criteria

A managed trigger cannot enter the fitting batch. Valid meshes remain available, and cancelling the batch keeps the setup usable.

## Tests and checks to run

Compile all three units with Clang, run the joined component tests and check mixed selections with a protected Volume Group.

## Risks and edge cases

Check scene switches, play and edit modes, cancellation and setup redirection.

## Documentation to update

Learn and changelog.d/1271-batch-guard.md

## Outcome

The 1263 independent review covered these v5 bindings. Joined checks pending.
Windows Clang C++17 syntax checks passed on the joined editor, panels and lessons translation units without overlays.
