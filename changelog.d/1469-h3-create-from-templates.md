## 2026-12-28 (round 1469): New project templates

**Asked:** Choose a template, target platform and renderer without risking an existing project.

**Added (task 1469, ADRs 0184 and 0223)**
- Studio, Game and Mobile presets supply editable platform and renderer choices and project lighting and performance defaults.
- The first sample scene uses the chosen F12 renderer. Later scene edits survive reopening.
- Cancellation skips disk access. Creation uses the existing empty-folder check and saves settings only when none exist.

**Checked:** Focused tests cover saved settings, first-save renderer selection, reopening edited scenes, cancellation, stale selections, occupied paths and repeat creation. Native execution awaits the coordinated build.

<!-- README -->
after: [Blendity Hub](docs/guides/projects.md) lists pinned projects
New projects can start with Studio, Game or Mobile settings and a choice of target platform and renderer.

<!-- docs/ARCHITECTURE.md -->
after: | `lightmap_uvs`, `RenderMesh::tri_corner`
| `hub_templates::create()` | `src/core/hub_templates.cpp` | Creates an empty project through project_files and saves template preferences using project_settings::Store (round 1469). |
