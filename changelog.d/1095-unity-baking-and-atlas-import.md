## 2026-12-23 (round 1095): Unity lighting in a scene copy

**Asked** Retain compatible HDR pages and UV2, protect native lighting and offer a local bake for unsupported combinations.

**Changed (task 1095, ADR 0183)** Unity rejects unresolved direct lights and unsupported pipelines before installing a linked page. Tools/Blendity/Bake Lighting in Scene Copy pauses auto-connect and starts a cancellable Unity bake after confirmation. Review the copy before saving. Linked static meshes are cloned and unwrapped if needed. Materials remain shared. Directional and shadow mask imports remain unavailable.

**Checked** Offline pipeline and channel decisions. Engine, player and rendered results await the joined matrix.

<!-- README -->
after: Unity Live Link applies completed Blendity lightmaps
  For incompatible lighting, disconnect and use Tools/Blendity/Bake Lighting in Scene Copy in Unity.
