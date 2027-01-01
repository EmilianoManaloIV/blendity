## 2026-12-28 (round 1473): Recover loose scenes

**Asked:** Find a standalone scene's project and explain which files are missing before opening it.

**Added (task 1473)**
- Compare nearby and bookmarked projects against native scene references. Show identical scene copies separately from matching asset paths.
- Locate opens against a selected project. Import and New Project reserve a fresh scene name, preserve existing files and accept an explicit source for missing assets.
- Locate and Import apply the startup manifest and legacy folder checks before changing the destination.

**Checked:** Scratch cases cover two matching projects, cancellation, collisions, stale input and paths outside Assets. Joined native execution is pending.

<!-- README -->
after: [Blendity Hub](docs/guides/projects.md) lists pinned projects, recent folders, available updates and release notes.
Loose scene recovery shows matching projects and missing assets before you choose Locate, Import or New Project (round 1473).

<!-- docs/USABILITY.md -->
after: | Exports, screenshots and renders always went to fixed project folders.
| Opening a loose scene could leave its textures unresolved. (round 1473) | Compare projects and missing references before selecting a folder or importing a copy. |

<!-- docs/ARCHITECTURE.md -->
after: | `VersionControlState`
| `hub_recovery::inspect`, `hub_recovery::recover` | Native scene references and project matches, followed by an explicit recovery choice (round 1473) | scene, hub_projects, project_files |
