## 2026-12-22 (round 1117): Blender surface previews

**Asked:** Translate packed and stylized materials while preserving local node edits.

**Changed (task 1117, ADR 0215)**
- Added a Blender preview API for staged materials, object-level restoration, tangent and packed maps, masked detail and baked procedural color. Toon bands and bump relief are approximations. Bake contact blends into base color.

**Checked:** CPU descriptor, staging and restoration tests. Blender tile comparison and joined Live Link remain pending.
