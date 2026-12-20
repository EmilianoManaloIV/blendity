## 2026-12-20 (round 843): Browse and save CC0 materials

**Asked:** Preview and download royalty-free textures from the internet in Blendity.

**Changed (task 0843, ADR 0189)**
- Window > Materials > Online searches ambientCG on request. Preview six results per page and download a 1K PNG material with source credit to the project. Assign it separately to keep scene changes under your control.

**Checked:** Live catalog, preview, package and rectangular map format probes. See task 0843 for joined editor verification status.

<!-- README -->
after: Recreated materials can be assigned at the original path immediately after they are saved (round 671).
  [Online materials](docs/guides/online-materials.md) in Window > Materials lets you preview and download CC0 textures from ambientCG into your project.

<!-- docs/ARCHITECTURE.md -->
after: | `editor/material_window.cpp` | A software-shaded preview sphere
| `editor/online_materials.cpp` | Opt-in ambientCG HTTPS search, preview and local 1K material import on a worker (ADR 0189) | Unity Project material assets and texture maps |

<!-- docs/USABILITY.md -->
after: | The render image panned with the middle button only
| Artists had to leave the editor to find free textures and bind each map. | Materials > Online previews CC0 materials and saves supported maps with a local material and source credit (task 0843). |
