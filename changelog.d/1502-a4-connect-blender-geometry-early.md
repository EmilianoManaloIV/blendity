## 2026-12-28 (round 1502): Paired Blender placements share live geometry

**Asked:** Keep linked placements and local rigs safe when a mesh changes.

**Changed (task 1502)**
- Paired Blender placements with the same managed source share compatible mesh data. Position edits keep the active mesh. Layout changes stage a replacement and leave unverified users on their original data.
- Freeze detaches a placement. Follow rejoins the current mesh. Unlink stops future placement updates. Local armatures, vertex groups and material overrides block unsafe writes.
- A full update can elect a new source after a freeze. Follower packets cannot overwrite an active source with older geometry.

**Checked:** 99 offline receiver and existing Blender policy tests passed. Native Blender and joined sender verification await a Hub slot.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Paired Blender placements can share a mesh, freeze their geometry or unlink from updates (round 1502).

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| A linked mesh could block edits to every paired Blender placement. (round 1502) | Verified placements follow together. Other users keep their original mesh when a full update replaces it. |

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| `managed_geometry.install` and `deform` | `bridges/blender/blendity_livelink/managed_geometry.py` | Paired Blender placement and catalog checks before shared geometry updates (round 1502) |
