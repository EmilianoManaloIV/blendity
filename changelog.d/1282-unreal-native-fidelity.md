## 2026-12-26 (round 1282): Preserve Unreal mesh UVs and authored LODs

**Asked:** Keep linked mesh UVs and saved lower-LOD material assignments intact in UE 5.8.

**Fixed (task 1282)**
- Store the exact authored UV count on the source mesh and initialize extra fast-build UV storage to zero. Verify the UVs of every indexed corner against its transmitted position, including UV0-only replay.
- Build each supplied LOD from its own geometry with reduction disabled. Report differences in material references, named slots and section assignments before saving. Exercise the current and original section maps in both stage and reopen.

- Keep the last valid preview when an incoming LOD group exceeds Unreal's limit or a mesh uses an invalid LOD index.

**Checked:** Focused Clang C++17 scene and lighting suite passed 120 checks. Hub's native SceneBridge, Stage1207 and fresh-process Reopen1207 rerun is pending.

<!-- README -->
after: Unreal Live Link queues native box reflection captures and preserves saved material slots across mesh LODs (round 1207).
Unreal mesh previews retain authored UVs and saved mesh copies preserve the material assignments of each supplied LOD (round 1282).

<!-- docs/USABILITY.md -->
after: | A lower Unreal mesh LOD could pick the wrong material after copying a linked mesh.
| Unreal could automatically reduce an authored LOD from the base mesh during copy. | A saved mesh copy builds each authored LOD directly and checks its source slot assignments before saving (round 1282). |
