## 2026-12-28 (round 1525): Choose project settings and an installed editor in the Hub

**Asked:** Browse new project templates and installed versions without starting an editor.

**Added (task 1525)**
- New Project lets artists change the template, target platform and renderer before creating the folder. The Mobile template and Mobile target have distinct controls. It shows which lighting and performance settings come from Global defaults and lets you keep either template value for this project.
- Installations lists detected editors and optional libraries. Choose a compatible version for a project and back it up before upgrading. The Hub remembers a confirmed choice and keeps the requested scene.
- Install a local Windows Full or Lite package or Linux AppImage alongside another version. The Hub checks local packages and library archives against the published release online. Disable downloaded libraries without deleting them, or restore a verified upgrade backup into a new folder.

**Checked:** Added shell event tests for browsing, cancellation, displayed and saved settings, changed defaults, occupied folders, backup, version confirmation, rejected package changes, disabled libraries and separate restore. The Windows run exposed a duplicate Mobile label. Added coverage for each choice separately. The repaired tests await a joined rerun.

<!-- README -->
after: [Blendity Hub](docs/guides/projects.md) lists pinned projects
  Choose a template, target and renderer in New Project. Installations shows editor versions and optional libraries and offers a backup before upgrading.
