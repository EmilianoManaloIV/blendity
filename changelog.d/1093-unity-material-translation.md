## 2026-12-23 (round 1093): Unity Live Link material profiles

**Asked:** Translate material channels and retain local shader choices.

**Changed (task 1093)**
- Standard, URP Lit and HDRP Lit share compatible materials and pack metallic, occlusion and inverse roughness. Height is a parallax preview. Bake unsupported UV layouts or assign a local shader for toon shading.

**Checked:** CPU material fixtures passed. Joined Unity rendering, offline persistence, frame timings and stress runs await Hub verification.

<!-- README -->
after: Godot Live Link can replace static compound collision
  Unity Live Link translates roughness into smoothness for Standard, URP Lit and HDRP Lit and keeps local shader assignments.
