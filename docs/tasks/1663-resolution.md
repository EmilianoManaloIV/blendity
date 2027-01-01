# 1663 Decal resolution controls
- **Status:** in review
- **Authorization:** Owner requested artist-facing UI testing and display fidelity repairs.
## Reproduction
Installed Full, GalleryMouse1653 UVFloor1660. Select floor decal > Decal Advanced > Resolution at 150% in 1602x932. The number input has no usable width. x2 tooltip describes sample noise. 512 hides fine border on the ten-metre floor, 2048 restores it.
## Acceptance
Keep direct numeric entry, half/double and presets usable without overlap at narrow and standard widths. Give resolution-specific tooltips and offer only legal power-of-two entries 16..4096. Preserve sample controls, custom values, undo and menu. Test narrow Inspector mouse actions and tips on UV decal, check existing sample tests. No data model change.
## Ownership
Implementer owns src/editor/panels.cpp, tests/test_decal_editor.cpp, changelog.d/1663-resolution.md. Hub owns builds, live desktop, test logs. No other changes.

## Implementation
InspectorReflector::samples reserves room for digits and the preset arrow. Controls wrap into separate rows at narrow widths. Resolution offers 16 through 4096 and describes pixel dimensions. The 1663 test checks the actual hit rectangles, tips, preset list, custom value and Edit menu undo at three widths. Hub verification pending.
## Verification
Full and Lite each passed 295 checks including 141 for 1663 after comparing control kinds by text. Linux rerun linux1663b.log passed the resolution and UV cases and both sample-project groups after copying the missing room and volume examples to scratch. Windows SDK Build and Test of UVFloor1661 at 2048 showed the gold border on the floor and both graphics in VRChat at spawn. This client run tested the asset saved by the prior build. Traversal and screen-reader navigation remain unverified.
## Final candidate
Independent review found that Custom hid the preset arrow and prevented selecting 16. The combo now uses no initial selection for Custom and uses its current result for painting. The 320, 480 scaled and 720 mouse tests select 128, type 200, select 16, then Undo to 200 and 128. Full and Lite each passed 156 resolution assertions and Linux passed 1361 including fixture checks in linux1664.log.
## Installed desktop check
Rollback local-build/rollback/20261231-123156. Full F74F8DC4 and Lite 1F0ED47F launched successfully from blendity/dist/windows. Opened GalleryMouse1653 from Full Hub. Both dome and floor graphics visible after reload. Stopped the listener, restored 1602 by 932, selected Decal test.001 and opened Decal Advanced. Number entry displayed 2048, separate row offered /2, x2 and nine presets. Selected 1024 then doubled back to 2048 and verified pixel-specific help. Accessibility tree exposes window chrome, so screen-reader support within custom controls remains unconfirmed.
