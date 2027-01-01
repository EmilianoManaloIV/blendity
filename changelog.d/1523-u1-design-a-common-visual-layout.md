## 2026-12-28 (round 1523): A common Project Hub window

**Asked:** Make all eight sections reachable before opening a project, with frequent actions first and advanced options close to the task.

**Changed (task 1523, ADR 0145 and 0184)**
- Start on Projects. Keep navigation alongside the content or use a section picker in short and narrow windows. F6 moves between navigation and content. Each section remembers its own scroll position and advanced controls.
- Route project selections after drawing. Keep the Hub open on cancellation or failure and show recovery and version choices in the same window.

- Choose a closed project scene in Recovery to browse its mesh history or restore a deleted reference. A restore saves the previous scene in project history first.

**Checked:** Headless cases cover labels, contrast, keyboard focus, scaling, navigation, cancellation, selection outcomes and closed-scene recovery. Execution awaits the joined build.

<!-- README -->
after:   Project Git tracks staged and working files and exposes whole-file conflict versions.
  The Project Hub opens on Projects. Press F6 to move between the section list and the current page, then Tab to reach an action.

<!-- docs/USABILITY.md -->
after: | Only text and number fields could take the keyboard
| A narrow Project Hub leaves little room for project actions. (round 1523) | A section picker replaces the sidebar and keeps the current page selected. |

<!-- docs/ARCHITECTURE.md -->
after: | `editor` | IMGUI toolkit
| `hub::Shell` | Project Hub navigation, per-section layouts and deferred project selection in `src/editor/hub_shell.cpp` | UI, platform and startup routing |
