## 2026-12-23 (round 1111): Godot lightmap inspection

**Asked:** Check static GI eligibility and inspect source lighting without extra direct light.

**Added (task 1111)**
- Validate UV2 and coordinate a confirmed Bake Lightmaps operation in a saved staging scene.
- Inspect a verified color page with an unshaded material. Keep direction and shadow masks on live lighting.

**Checked:** CPU fixture checks are separate from the pending Godot bake, reopen and export checks.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  The Godot addon provides a linear lightmap inspection material and preflight for staged LightmapGI bakes.

<!-- docs/ARCHITECTURE.md -->
after: | Godot `link_colliders.gd`, `link_applier.gd`
| Godot `bake.gd` | `atlas_preview.gdshader` | Decode verified BAP1 color on a worker, create the preview on the main thread and coordinate manual editor bakes on saved copies (round 1111) |
