## 2026-12-25 (round 1264): Customize Lighting and Materials by workspace

**Asked:** Put everyday actions first and make keyboard navigation safe when controls move.

**Changed (task 1264)**
- Save mode, pins, visibility and order per workspace. Show recovery help for unreadable layouts.
- Keep keyboard focus on the intended action and add help for Inspector, baking, reports, notifications and Live Link. Extend the Learn lessons for layouts and Modeling search.

**Checked:** Focused Windows CPU tests passed 1,638 checks. Six source checks cover editor hookups. Joined editor stress, restart and interactive checks remain with Hub.

<!-- README -->
after: Press and release **Alt** by itself to focus the menu bar.
In Lighting or with a material selected in Materials, choose **Customize** to pin, hide or move actions in this workspace. **Restore defaults** resets the current panel.

<!-- docs/USABILITY.md -->
after: | Only text and number fields could take the keyboard
| Moving or hiding an action could send Enter to its replacement. (round 1264) | Keyboard focus follows the action ID and clears if the action disappears. |
