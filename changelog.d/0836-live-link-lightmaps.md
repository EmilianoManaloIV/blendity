## 2026-12-19 (round 836): Unity Live Link applies completed lightmaps

**Asked:** Send Blendity bakes to Unity automatically and keep the lightmaps in a dedicated folder.

**Changed (task 0836, ADR 0183)**
- Unity Live Link 1.2.0 stores HDR colour pages in `Assets/Blendity Live Link/Lightmaps/` and
  applies them to matching linked meshes using the baked UV2 charts.
- Rebakes reuse identical files. Clearing the bake clears the linked assignments and keeps the files.

**Checked:** See task 0836 for the bake and Unity replay checks.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Unity Live Link applies completed Blendity lightmaps from `Assets/Blendity Live Link/Lightmaps/`.

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| `Link::Impl::lightmaps`, Unity `LiveLinkApplier` | Capability-gated HDR pages and GLB baked triangles with UV2, persisted per linked renderer | ADR 0183 | task 0836 |
