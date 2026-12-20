# 0847: Consistent button layout and keyboard help

- **Status:** in review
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
The independent reviewer approved the shared button changes. The pixel tests in tests/test_hci.cpp exercised enabled and disabled states at both scales, clipping, blocked input and exact UTF-8 truncation against the previous implementation. The full live sweep matched the 0846 baseline with three existing narrow axis handles. Separate detached-window and physical touch checks are still open.

The Windows full-library and Linux dependency-free builds included the editor, tests and stress executable. The HCI, input and editor groups passed 2,411 / 283 / 5,197 checks on Windows and 2,406 / 283 / 5,193 on Linux. Windows quick editor stress completed 1,500 frames and 2,674 events with zero stale pictures, missed changes or crashes. Reproduce with the three groups and the editor section in stress/stress_main.cpp. No real-device latency or speedup claim.
