## 2026-12-26 (round 1207): Unreal lighting and saved mesh references

**Asked:** Use native Unreal captures and lighting and verify saved Content references after reopening.

**Changed (task 1207)**
- Queue native reflection capture after v1 box placement and expose **Recapture linked reflections** for receiver-owned previews. Preserve receiver-local overrides and report irradiance volumes as requiring native GI.
- Bind saved LOD sections by source material slot name. Check saved material references, section assignments and the native geometry, build settings, section flags and collision fingerprint before reusing an occupied revision.
- Check saved material references when qualifying a staging map for native Lightmass. The staged map fixture exercises conflicts and verifies saved material and lower LOD references in a separate process.

**Checked:** Clang C++17 reflection placement and existing focused atlas and bake qualification checks passed. Unreal compilation, rendered reflections, Lightmass and the fresh process fixture remain pending Hub verification.

<!-- README -->
after: Unreal Live Link keeps mesh material sections and both transmitted UV channels and preserves local children when linked actors are removed (round 1206).
Unreal Live Link queues native box reflection captures and preserves saved material slots across mesh LODs (round 1207).

<!-- docs/USABILITY.md -->
after: | An Unreal linked mesh could lose its second UV channel or leave stale previews after replacement or deletion.
| A lower Unreal mesh LOD could pick the wrong material after copying a linked mesh. | Static mesh copies bind each LOD by its source slot and refuse conflicting reuse after a local material edit. Use Recapture linked reflections when nearby geometry changes (round 1207). |

<!-- docs/ARCHITECTURE.md -->
after: | Unreal `read_glb`, `FillDescription`, `Rebuild` and `Remove`
| Unreal `PlaceBox`, `ApplyLighting`, `BlendityStaticAssets::Save` and `BlendityBake::Qualify` | Map reflection probes to native capture geometry, queue receiver-owned captures, and validate durable material and section references for generated meshes and native lighting (round 1207). |
