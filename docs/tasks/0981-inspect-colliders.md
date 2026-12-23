# 0981: Inspect saved colliders through walls

- **Status:** in review
- **Authorization:** The owner wants to see collider outlines through walls while inspecting them, including in rooms and open worlds.
- **Requirements:** R-09, Q-03
- **Decisions:** ADR 0202, ADR 0204

## Scope

Show a dim outline through occluders for the active object's explicit collision geometry and basic fit preview, with stronger visible edges. Draw the selected applied advanced set using the shared wire renderer. Leave distant unselected objects depth tested. Preserve normal saved colors, preview-only semantics, the Game view, scene depth and picking. Avoid drawing the saved shape over a pending preview.

## Acceptance

Test recorded draws for active and background colliders and verify no writes to the scene. Validate preview clipping and occlusion alongside 0980. Keep invalid or stale compounds out of the overlay.
