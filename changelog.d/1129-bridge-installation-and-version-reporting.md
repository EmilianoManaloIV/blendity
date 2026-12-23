## 2026-12-23 (round 1129): Preview Live Link bridge changes

**Asked:** Show the installed bridge version and protect existing projects during updates.

**Changed (task 1129, ADR 0086)**
- Preview Bridge Changes compares the selected destination with the bundle. The Console keeps the target, engine and bridge versions and file counts. Unknown engine versions are labeled. Declared incompatible versions and downgrades are refused.
- Use `livelink install preview unity <project folder>` with unity, godot or unreal. For the detected Blender user extension use `livelink install preview blender`. Omit preview to install. Use replace in its place only after reviewing local edits.
- Changed files are backed up under .blendity-bridge-backup-* in the project or Blender extensions directory. If interrupted, close the engine, follow rollback.txt, copy the listed .bak files back without the suffix and remove files listed as additions after checking for subsequent edits. Separate Blender preferences are outside file rollback.

**Checked:** CPU inventory of four baseline manifests and entry files. Native ll125_1129, Live Link, editor and responsiveness checks await joined verification.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Use Preview Bridge Changes in Live Link to inspect a project before installing its bridge (round 1129).

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| A bridge update could overwrite project edits. | Preview shows installed and bundled versions. Replacing differing files takes an explicit Console command and keeps a backup (round 1129). |

<!-- docs/ARCHITECTURE.md -->
after: | `Editor::livelink_write_discovery`, `livelink_autostart`
| `ll125::install_bridge` (`editor/ll125/ll125_installer.cpp`) | Compares native bridge files, validates engine metadata and restores file changes after failed activation (round 1129). |
