## 2026-12-20 (round 862): Reach every panel in My Tools

**Asked:** Keep custom controls accessible and preserve personal layouts across restarts.

**Changed (task 0862)**
- My Tools shows previous and next buttons when the tabs overflow. The selected panel survives a restart and deleting an earlier panel keeps the current selection.
- Hover a custom button for its bound shortcut or a reason it is unavailable. Load Layout Only warns if no usable main tab would remain.

**Checked:** Added input cases for customized tools, saved layouts, detached windows and legacy tab identities. See task 0862 for runtime status.

<!-- README -->
after:   On two-core systems, heavy automatic overlap checks after large edits wait briefly for the geometry to settle (round 669).
  [Switch panels in My Tools](docs/tasks/0862-customization.md#using-my-tools) even in a narrow window.

<!-- docs/USABILITY.md -->
after: | Four colour signals for two tab states
| My custom panel tabs run out of room. | Use the arrows beside the selected name. My Tools remembers the panel you used last (task 0862). |
