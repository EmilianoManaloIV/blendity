## 2026-12-31 (round 1643): Surface attachment for decals

**Asked** Keep a mark on a moving surface through poses, sculpting and subdivision.

**Added** Planar and conforming decals can follow a single target by tracking the marked point in its triangle. A topology change searches near the latest pose and keeps the image direction. Equally close disconnected surfaces prompt the artist to pick the surface again.

**Checked** GCC syntax validation passed for the attachment and its tests. The Windows Full suite passed 9,558 checks. The attachment tests cover a posed shoulder, a folded sheet, subdivision, ambiguous sheets, a sculpted pole and the editor's Freeze, Auto Conform, save and undo flow.

<!-- README -->
after: Project decals onto flat, uneven, cylindrical and spherical surfaces (round 1637).
Keep a planar or conforming decal attached to a moving surface as its mesh deforms (round 1643).

<!-- docs/ARCHITECTURE.md -->
after: | `decal::project` | `src/scene/decal_projection.cpp`
| `decal::attach` | `src/scene/decal_attachment.cpp` | Recover the current projector pose from a saved triangle attachment and reconstruct it after subdivision. |
