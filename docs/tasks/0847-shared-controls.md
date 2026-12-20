# 0847: Consistent button layout and keyboard help

- **Status:** approved
- **Authorization:** Owner-approved 1.2.1 shared controls pass
- **Requirements:** R-07, R-08
- **Decisions:** ADR 0191
- **Implementation:** Hub, independent test and review roles
- **PR:** pending

## Goal
Keep labels legible as commands become unavailable. Give keyboard users the same explanation as pointer users.

## Scope
- In: shared label, icon and frame metrics, focus and selection cues, overflow and disabled help. Measure long UTF-8 captions in linear time and compare all widths to the old layout.
- Out: saved preference controls (0849) and workflow-specific layout adoption.

## Likely files
- src/editor/ui.h and ui.cpp, tests/test_hci.cpp.

## Acceptance criteria
1. Enabled and unavailable buttons use identical layout. Retain the entire word before an optional icon. Bound drawing at narrow widths and large scales.
2. Preserve the two-tone focus outline. Reveal an abbreviated action name and reason together on focus. Neither click nor Enter may run it.
3. Keep previous hit rectangles, IDs and keyboard traversal. Check scaled windows, long text and modal focus.

## Tests and checks to run
- HCI, input and editor groups on Windows and Linux, live sweep against 0846, editor stress and CI.

## Risks and edge cases
Zero-sized cells, old layouts, concurrent popups, disabled-to-enabled transitions and tooltips at identical coordinates.

## Documentation to update
Record shared behavior in changelog.d/0847-shared-controls.md and ADR 0191.

## Outcome
Pending the joined checks. Compare tests/test_hci.cpp and tools/hci_sweep.py with the 0846 baseline.
