## 2026-12-26 (round 1161): Scoped artist settings

**Asked:** Keep explicit settings for each project, repository, workspace, material, object and texture. Let artists reset one choice independently.

**Added (task 1161, ADR 0223)**
- A scoped settings store with project defaults, per-object lighting inheritance and individual resets.
- Separate project and local payloads with deterministic ordering and atomic rejection of damaged data.
- Project file helpers check the last loaded bytes under a writer lock before replacing Blendity.settings or Blendity.local.settings.

**Checked:** Focused Windows Clang run passed 331 checks. Joined editor checks are pending.

<!-- README -->
after: Project Git tracks staged and working files and exposes whole-file conflict versions.
Project settings support individual object, material and texture overrides. Repository and workspace choices are local.

<!-- docs/USABILITY.md -->
after: | The keymap preset dropdown in Preferences closed the dialog.
| An object needs a different lighting mode from the rest of its project. | Change or reset the object's override independently. Reset follows the current project default (round 1161). |

<!-- docs/ARCHITECTURE.md -->
after: | Keymaps and shortcuts
| Scoped artist settings | `editor/artist126/settings/a126_settings_store.h` | `test_a126_settings` (round 1161, ADR 0223) |
