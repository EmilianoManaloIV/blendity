## 2026-12-28 (round 1467): Choose a project before editor startup

**Asked:** Open Projects without touching a default project or starting Live Link.

**Changed (task 1467, ADR 0184)**
- Route interactive launches through Projects or the direct file resolver before constructing an editor. Cancel closes the launcher. A confirmed choice replaces any stale launch paths.
- Accept a preferred editor handoff only for an explicit project and consume its launch marker before editor initialization.
- Keep the chosen workspace layout and UI scale when another installation opens the project.
- Keep automated checks and screenshots on their existing paths.

**Checked:** Static launch order and fragment checks. Native checks await the joined Hub build. No geometry changes.

<!-- README -->
replace: 1. Install and open Blendity. It starts in a sample scene; your work is saved in **BlendityProject** in your home folder.
with: 1. Install and open Blendity. In **Projects**, choose an existing project or create one to start editing.

<!-- docs/USABILITY.md -->
after: | Shift+R (Draw Piece)
| Launching Blendity could create a sample scene before you chose a project. (round 1467) | Projects opens first. Closing it leaves your project files untouched. |

<!-- docs/ARCHITECTURE.md -->
after: | `ac123::walk_route`
| `startup::route` | `src/app/startup_route.h` | Routes interactive requests to Projects or direct resolution. Only an accepted local project reaches editor construction (round 1467). |
