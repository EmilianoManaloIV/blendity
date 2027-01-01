# 1670 Keep scene picking usable with notifications
- **Status:** in review
- **Authorization:** Owner asked for a UI accessibility audit and corrections as found.
## Reproduction and acceptance
Both Full and Lite editor suites regress in three round 468 tests after 1653. The first real gizmo drag after a refused script must move the hand and a click must pick the Cube after rejected parameters or secondary window interruption. Investigate notice placement in the 2 by 3 layout. Keep picking near viewport center accessible when warnings stack. Preserve visible, clickable notices, wrapping, Fix, log behavior, and 1653 reservations in shallow views. No click-through, suppressing warnings, clearing tests, sleeps or weakened assertions. Add regression exercising a stack at the actual view size and click location. Keep tests 1653, 468, editor green.
## Ownership
UI implementation owns src/editor/toasts.cpp, tests/test_editor.cpp and changelog.d/1670-notices.md only. Hub owns this spec, scratch diagnostic, tests and builds. No other writers on these files.

## Diagnosis and review
Before this correction both Windows editor groups failed three checks. A disposable toasts.cpp diagnostic recorded actual presses consumed by messages in the Scene rect (2,108,876,409). The warning rectangles were (306,275,267,30) after an IK refusal, (351,289,178,30) for the invalid ruler and (154,311,571,30) after a second window interrupted a drag. The original tests remain unchanged. A new mouse test faces the Cube so its X arrow points right as required by r34_gizmo_drag_x. The initial angled test camera missed that arrow.
The first placement change fixed all three failures. The independent reviewer identified a stack of three two-line messages that fit below center with a reduced margin. The final implementation clamps to that available space while preserving the stats, gizmo, Adjust Last and Blockout reservations. Very shallow layouts may still use the entire available area. Independent review approved 048D2D60 and test 725C57D1. The final Full and Lite runs each passed the 31 new checks, the 79 existing drag checks, and the 48 compact layout checks.
Final full editor group passed 5,835 checks on Windows Full and 5,866 on Lite, recorded in full-editor-stack1670.log and lite-editor-stack1670.log. Linux before the fix reproduced all three original failures.
Linux passed 6,582 editor checks, including the three previously failing interactions. See local-build/verification/audit1650/RESULTS-1670.md and editor-1670.log.
