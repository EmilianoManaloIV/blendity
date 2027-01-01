## 2026-12-28 (round 1474): Open a project or scene in its preferred editor

**Asked:** Let artists open a project or scene directly, including when the preferred editor or original project is missing.

**Changed (task 1474, ADR 0184)**
- Resolve project folders, Blendity.project files and scenes under Assets before launching an editor. Send loose scenes to Recovery and missing versions to Installations.
- Pass paths as separate arguments to the selected installation. A failed or repeated handoff stops the launch.
- Reject incomplete scene line endings and truncated compressed headers or first blocks before starting another editor.

**Checked:** Added scratch cases for normal launch, direct opens, offline recovery, missing versions, malformed inputs and single dispatch. Native verification awaits the joined Hub build. No geometry changes.

<!-- README -->
after:   [Review scene destinations and model files](docs/guides/projects.md#check-a-destination) before replacing them.
  Double-click **Blendity.project** or a project scene to open it. For a loose scene, use **Recovery** to locate the project.

<!-- docs/USABILITY.md -->
after: | Shift+R (Draw Piece)
| Opening a loose scene could select an unrelated project. (round 1474) | Recovery lets you locate the project before opening the scene. |

<!-- docs/ARCHITECTURE.md -->
after: | `ac123::walk_route`
| `startup::dispatch_target` | `src/editor/hub_open.cpp` | Resolves the project and editor before returning a local open, external handoff or Hub prompt (round 1474). |
