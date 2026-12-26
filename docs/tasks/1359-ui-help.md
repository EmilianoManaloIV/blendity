# 1359: Keep Lighting counts visible and explain editor actions

- **Status:** in review
- **Authorization:** Owner-approved 1.2.6 plan, Hub round 1359 assignment for PR #556 UI failures on 3a89f6bd7.
- **Requirements:** Q-usability, editor UI and visual version control in the 1.2.6 brief
- **Decisions:** none needed
- **Implementation:** assigned ui1359 implementer
- **PR:** [#556](https://github.com/EmilianoManaloIV/blendity/pull/556) via Hub

## Goal
Artists can read current lighting mode and bake counts together, discover what a control does or why it is unavailable, and find GitHub actions under consistent names.

## Scope
Repair the hosted sweep, Lighting visibility and wording failures. Preserve actions, keyboard behavior, disabled reasons, workspace customization, audit thresholds and all HCI assertions. Exclude unrelated integration and builds.

## Likely files
- src/editor/panels.cpp, src/editor/ui.cpp (shared disabled reason registration for Materials and Modeling)
- src/editor/version_control_github.cpp, src/editor/lessons.cpp and tests/artist126/accounts/a126_accounts_activity_test.cpp

- tests/test_hci.cpp (disabled reason before hover)

## Acceptance criteria
1. Add Reflection Probe, Assign to Selection, Connect Vertices and Dissolve expose help without prior hover. Disabled actions retain their specific reasons.
2. Automatic and manual status and GI counts remain readable with hover detail at tablet and wide sizes, including baked data. Keep Generate and Clear visible.
3. All five GitHub labels pass both wording audits. Learn and event tests use matching labels.

## Tests and checks to run
Run both HCI Python audits with --check, inspect hosted diagnostics and check focused controls and status geometry, fragment and diff. Hub runs tests/test_hci.cpp sweep and Lighting round 592, modeling, accounts and probe events on joined builds.

## Risks and edge cases
Disabled hover takes precedence over normal help. Dynamic bake messages and wrapped controls consume narrow pane rows.

## Documentation to update
changelog.d/1359-ui-help.md including README and usability notes.

## Outcome
Hosted Linux ci556-160529144341.log lines 7955–7960, 8394–8400 and 12201–12208 exposed missing help, clipped counts and five casing violations. Registering disabled reasons before hover, explaining probe creation and moving counts just below the mode addresses these causes. The independent test engineer confirmed the probe guard preserves disabled reasons. Both HCI audits returned zero findings. All six changed translation units passed Clang C++17 syntax checks and the fragment check passed. A focused native smoke reproduced missing disabled help on the base and passed registration, dwell and refusal on the candidate. The independent code reviewer approved with no findings. Joined runtime, hosted CI and publication remain with Hub.
