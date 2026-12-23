## 2026-12-22 (round 1049): Offline volume transfer manifests

**Asked:** Keep volume definitions and profile requests identifiable when sending files between tools.

**Added (task 1049)**
- An explicit `.vgmanifest` companion and a read-only binding preview. Stable node tokens survive object renames. The preview flags missing or changed content, ambiguous targets, trigger checks and unresolved profiles.

**Checked:** Focused verification and joined-suite status are recorded in the task spec.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  [Offline volume companions](docs/guides/volume-manifest.md) let you preview object and profile matches before binding a transferred scene.

<!-- docs/ARCHITECTURE.md -->
after: | `scene/scene_io.cpp`
| `scene/vg124/manifest.cpp`, `editor/vg124/manifest.cpp` | Offline volume companion with vg1 group records, object matching and a dry-run binding report (round 1049) | - | [Format and limits](guides/volume-manifest.md) |
