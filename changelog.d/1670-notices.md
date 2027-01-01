## 2026-12-31 (round 1670): Keep scene controls reachable under stacked warnings

**Fixed** In the 2 by 3 layout, stacked warnings could intercept the next click on an object or its Move handle. Blendity measures the stack first and places it below the center when there is room. Shallow views still use the full space between overlays.

**Checked** Added a mouse regression for picking the Cube, dragging its Move handle and opening Console from a warning with three messages on screen. Short and wrapped warnings passed 31 checks in both Windows builds, plus 79 existing drag checks and 48 checks of compact notification layouts.

<!-- docs/USABILITY.md -->
append:
| Stacked warnings could block an object or its Move handle in the 2 by 3 layout. (round 1670) | Fixed | Leave the center clear whenever the stack fits below it. |
