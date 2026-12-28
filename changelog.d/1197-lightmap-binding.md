## 2026-12-25 (round 1197): Validate the current lightmap binding

**Asked:** Make stale renderer lightmap bindings safe across atlas repacks.

**Changed (task 1197, ADRs 0183 and 0114)**
- Compare the persistent target, mesh revision, UV channel, atlas revision, page and scale-offset before using a binding.

**Checked:** The focused binding cases cover repacks, cross-scope reuse and invalid atlas coordinates. Joined editor and receiver verification remains with the hub.

<!-- docs/ARCHITECTURE.md -->
after: | `lightmap_layout`, `LightmapUvCache`
| binding_matches() (editor/artist126/lighting/a126_lighting_binding.cpp) | Compare the persistent target, mesh revision, UV channel, atlas revision, page and scale-offset before using a binding. | Task 1197 |
