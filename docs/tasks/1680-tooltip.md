# 1680 Keep open menus readable
- **Status:** in review
- **Authorization:** Owner requested application-wide UI checks and fixes. Local only.
## Acceptance
During the Mouse1678 desktop pass, leaving the pointer over Window Style after clicking it obscured the first rows with the control help text. Suppress underlying hover tips while a menu is open. Preserve help on popup items, keyboard navigation and normal delayed tips after dismissal. Prove with a real delayed mouse hover, open combo and dismissal. No UI layout or shortcut changes.
## Ownership
| Role | Files |
| --- | --- |
| Implementer | src/editor/ui.cpp, tests/test_hci.cpp, this task and changelog.d/1680-tooltip.md |
| Test engineer | tests/test_hci.cpp after implementation |
| Reviewer | Read only |
| Hub | builds and desktop |
Disjoint from 1677 to 1679. Use 1680 in regression name.

## Implementation and evidence
Context::open_popup clears any queued hover tip and resets the hover timer. Context::tooltip still records help for the accessibility sweep and skips hover tips from lower layers. The keyboard help path remains available under ADR 0145. The 1680 tests in tests/test_hci.cpp drive the toolkit with a stationary pointer, mouse press and release, Escape, and elapsed time. A second test checks the reason on a disabled popup item. Build and desktop verification belong to the hub.

The Windows Full 1602 x 932 desktop retest reopened Arcade with all 13 objects. With the pointer on the arrow, the list stayed legible from Opening Only to Round, and selecting Grid set the field to Grid. Full and Lite each passed 14 checks under 1680 and 8 under 0850: a menu can hand focus. See local-build/verification/audit1650/*-1680.log.
