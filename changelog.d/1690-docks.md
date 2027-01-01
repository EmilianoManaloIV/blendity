## 2026-12-31 (round 1690): Retire the 2D Drawing windows

**Asked:** Remove the 2D editor and keep existing arrangements usable.

**Changed (task 1690, ADR 0255)**

- Removed Draw and Layers from the menus, palette, layouts and custom tools. Window > Board and Reference & Planning retain the reference board.
- Saved layouts keep the surviving tabs and their selection. Empty panes collapse. An empty main layout opens Default and an empty floating window is skipped.
- Preserved numeric IDs for saved layouts and kept the modeling tools.

**Checked:** Reviewed the layout, menu and preference paths. Added tests for legacy docks, custom tools, Board and a History Redo click. Replaced obsolete authoring expectations as recorded in task 1690. The hub owns build and runtime checks.

<!-- README -->
after: Narrow docks adapt to the actions in the current tab.
Window > Board and Reference & Planning keep images beside the Scene view.

<!-- docs/USABILITY.md -->
after: | Drawing on the Draw tab's Paper drew into the scene
| A saved arrangement could contain the retired Draw or Layers tab. | The editor preserves the remaining tabs and closes empty panes. An empty main dock opens Default (round 1690). |

<!-- docs/ARCHITECTURE.md -->
after: | `Module`, `module_of`, `modules`
| `retired_window`, `Editor::dock_parse`, `Editor::restore_windows` | The dock reader omits retired IDs and collapses empty splits for the main and floating windows. The registry preserves the numeric slots (ADR 0255). | - | - (task 1690) |
