# 1357: Keep Stairs fit defaults consistent in the Inspector

- **Status:** in review
- **Authorization:** Hub assignment 1357 under the approved 1.2.6 plan, following task 1233.
- **Requirements:** R-01, R-03, Q-03 through Q-06
- **Decisions:** ADR 0242, no format change
- **Implementation:** inspect1357
- **PR:** #556 via Hub

## Goal

Choosing or resetting Stairs should show the intended 0.20 m missed allowance without reporting an override. Previously the Inspector changed that value after loading the preset.

## Scope

Share the current preset distances across selection and description. Preserve stored distances, all other presets and existing regression assertions. Leave fitting algorithms to 1356.

## Likely files

- src/editor/ac123/inspector.cpp and src/scene/ac123/profiles.cpp
- tests/ac123/test_profiles.cpp and existing coverage in tests/ac123/test_inspector.cpp

## Acceptance criteria

1. All eight choices match both profile distances exactly. Stairs starts at 0.20 m missed and 0.005 m excess, with no spurious override in its description.
2. Old p1 Stairs records with 0.005 m missed and custom records retain their values through decode and encode.

## Tests and checks to run

Run focused CPU preset and profile checks, fragment validation and diff checks. Hub runs the joined 0956 keyboard regression, affected groups and editor on Windows and Linux and hosted CI. No geometry algorithm changes or new stress work.

## Risks and edge cases

Changing defaults must never reinterpret stored overrides. Check explicit old distances independently of current defaults.

## Documentation to update

Add changelog.d/1357-stairs-defaults.md.

## Outcome

Hosted jobs 160528043745 and 160529144341 failed the exact comparison at tests/ac123/test_inspector.cpp:709 before keyboard input. A Windows Clang harness using the extracted selection functions and real profile code reproduced one mismatch in eight choices on 3a89f6bd7 and zero after the fix. An independent test worker ran the profile tests with a lightweight runner. Two of 327 checks failed on the baseline and all 327 passed on the candidate, including legacy and custom p1 records. Fragment and diff checks passed. The isolated Inspector link lacks editor dependencies. Joined keyboard, platform and CI runs remain with Hub.
