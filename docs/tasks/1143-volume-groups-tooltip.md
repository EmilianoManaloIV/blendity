# 1143: Explain the Volume Groups Inspector button

- **Status:** approved for dispatch
- **Authorization:** Hub assignment to repair the Linux HCI baseline for the approved 1.2.5 overhaul.
- **Requirements:** R-01, Q-03
- **Decisions:** ADR 0123, 0134
- **Implementation:** corrective baseline
- **PR:** pending hub integration

## Goal
Explain the Volume Groups button when hovering it in the Inspector. Linux job 158207498071 reported a missing tooltip in the humanoid puppet posing scenario.

## Scope
Only the existing Inspector button help. Preserve navigation, layout and all HCI test criteria.

## Likely files
- src/editor/panels.cpp
- changelog.d/1143-volume-groups-tooltip.md

## Acceptance criteria
1. The button has adjacent nonempty help that describes its browser action.
2. The existing HCI live sweep reports zero missing tooltip findings and passes without test changes.

## Tests and checks to run
Compare baseline and corrected source, check changelog and whitespace. Hub runs BLENDITY_TEST_FILTER="hci: the live sweep" on Windows and Linux, then HCI and editor groups and editor stress before CI.

## Risks and edge cases
Place help before another widget can take ownership of the hover target. Keep the original click path.

## Documentation to update
Round 1143 fragment.

## Outcome
Static comparison with 439a18a3 confirmed the only code change is the tooltip immediately after the button. The browser default is unchanged. Changelog validation passed for 87 fragments. Runtime sweep, independent review and CI pending with hub.
