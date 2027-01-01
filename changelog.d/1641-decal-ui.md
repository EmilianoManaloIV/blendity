## 2026-12-31 (round 1641): Place decals from an image or an image plane

**Asked:** Make image placement, projection settings and surface selection accessible in the editor and by command.

**Added (task 1641, ADR 0251):** Choose Decal from the creation menu or Textures > New. Aim the projection volume over a surface, click to place it or press Escape to cancel. In the Inspector, choose a target, projection, output and channel settings. Freeze a wrapped mesh or refresh a projected texture. The Surface Decals lesson includes a short exercise.

**Checked:** MSVC syntax checks passed for the UI, Textures window and lesson. The integrated Lite test exercised placement, Escape, Freeze, Auto Conform and Project to UV in a narrow Inspector. The hub owns the final combined runs.

<!-- README -->
after: model, face-corner paint that survives mesh editing, and texture baking.
  Place an image as a wrapped mesh or project it into a texture with the Decal tools (round 1641).
