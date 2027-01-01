## 2026-12-28 (round 1496): Transfer a complete bake revision

**Asked:** Keep the last complete bake if a replacement page is missing or invalid.

**Changed (task 1496, ADRs 0183, 0211 and 0213)**
- Peers offering bake127 receive the complete set of referenced HDR pages, renderer assignments, scale, offsets and ordered UV2 in one acknowledged atlas transfer. Existing peers continue to receive deltas.
- Validate the snapshot against current assignments before committing native resources and advancing the revision journal.
- Check complete revisions on the Unity installation path, Blender and Godot previews and Unreal atlas inspection. Retain the previous assignments when validation fails.

**Checked:** Ten offline Blender fixture tests passed, including chunk receipts and rollback on a simulated link failure. Six offline Godot qualification checks passed. Native engine runs remain pending.

<!-- docs/ARCHITECTURE.md -->
after: | `Link::Impl::lightmaps`, Unity `LiveLinkApplier`
| `BakeAdapter::submit`, `bake_revision::apply` | Negotiated complete atlas snapshots with validated page and renderer records and a single revision checkpoint | ADR 0213 | task 1496 |
