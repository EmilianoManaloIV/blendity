## 2026-12-13 (round 742): A Version Control panel for project work

**Asked:** Manage project history, resolve whole-file scene conflicts and work with GitHub pull requests inside the editor.

**Added (task 0742, ADR 0169)**

- Dock Version Control from Window or start a clone from File. Inspect both index and working-tree changes, stage paths, commit, switch branches and sync with GitHub.
- Compare three conflict stages and preserve a second copy under an unused filename. Review a changed open scene before reloading or saving over it.
- Check the GitHub account, review committed files for private publication and inspect or create draft pull requests. Learn includes a Version Control exercise.

**Checked:** See the verification evidence in the task spec.

<!-- README -->
after: - **The Learn tab** (F1) - interactive lessons with Try-it buttons.
- **Version Control** — inspect and commit project changes, resolve scene conflicts, and review GitHub pull requests in a dockable panel. [Guide](docs/guides/version-control.md)

<!-- docs/USABILITY.md -->
after: | Getting a scene into Blender or Unity meant exporting
| Reviewing a scene conflict required leaving the editor. | Version Control shows base, local and incoming versions and can preserve the opposite version under a new filename (round 742). |

<!-- docs/ARCHITECTURE.md -->
after: | `editor` | IMGUI toolkit
| `VersionControlState` | Project-bound worker for Git and GitHub requests with editor-thread delivery and scene-save guards | ADR 0169 |
