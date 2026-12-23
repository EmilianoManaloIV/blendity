## 2026-12-22 (round 1031): Mesh-only region detection

**Asked:** Recover enclosed regions from edited bakes, joined meshes and imports.

**Added (task 1031)**
- Find the cells reachable from an owner-local seed using exact rectangular walls and optional temporary portal cuts. Return the disjoint cell boxes for a bounded region.
- Show manual draw or fit guidance when the seed leaks, the shell is ambiguous, or the geometry or search budget prevents a result.

**Checked:** Nine focused Windows tests passed with 263 checks. Joined checks remain with the Hub.

<!-- README -->
after:   Bend individual Blockout pieces along a path with the Curve modifier.
  Preview a region from a point inside an edited or imported mesh with axis-aligned rectangular walls (round 1031).

<!-- docs/ARCHITECTURE.md -->
after: | `ac123::analyze_input`
| `vg124::infer_region` (`scene/vg124/inference.*`) | Seeded owner-local enclosure from rectangular mesh faces and temporary portal cuts | Mesh corner topology and bounded cell flood | task 1031 |
