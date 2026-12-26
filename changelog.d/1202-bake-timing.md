## 2026-12-25 (round 1202): Queue lighting changes by bake timing

**Asked:** Choose between Smart Automatic, Fully Automatic and Manual lighting updates.

**Changed (task 1202, ADRs 0183 and 0114)**
- Combine revisions per lighting target, defer heavier work during edits, and gate Smart full-scene bakes on current approval.

**Checked:** The focused timing cases cover cheap work, expired approvals, stale results, cancellation and Bake Changes. Joined editor and receiver verification remains with the hub.

<!-- docs/ARCHITECTURE.md -->
after: | `lightmap_layout`, `LightmapUvCache`
| BakeQueue (editor/artist126/lighting/a126_lighting_timing.cpp) | Combine revisions per lighting target, defer heavier work during edits, and gate Smart full-scene bakes on current approval. | Task 1202 |
