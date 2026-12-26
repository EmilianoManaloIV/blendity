# 1109: Godot material translation

- **Status:** in review (approved for dispatch)
- **Authorization:** owner 1.2.5 plan, Hub brief 1109, base 439a18a3
- **Requirements:** R-05 colour/PBR, R-06 import, R-11 emission and UV2, R-10 unchanged camera path, Q-03 through Q-06
- **Decisions:** ADR 0215 (surface producer), 0123 and 0134
- **Implementation:** Godot receiver module
- **PR:** Hub integration

## Goal
Reconstruct negotiated surface slots in Godot without editing shared meshes or local overrides.

## Scope
Build fresh StandardMaterial3D resources or spatial shaders for packed maps and independent sampling. Caller owns negotiation, texture readiness, atomic assignment, undo and legacy handling. Exclude displacement and lighting bakes.

## Likely files
- bridges/godot/addons/blendity_livelink/materials.gd
- tools/ll125/tests/1109/

## Acceptance criteria
1. Preserve linear channels, colour decoding, normal orientation, emission and transformed UVs. Mask cutoff keeps equality, double-sided disables culling.
2. Seam masks control only neighbour mixing. Reject invalid input with a diagnostic and preserve the previous material.
3. Independent builds isolate instance changes and survive resource reload on Forward+ and Compatibility.

## Tests and checks to run
Exercise native, shader, invalid, instance and persistence fixtures in isolated Godot projects on both profiles via Hub. Check bounded CPU translation without image processing. Joined Live Link, editor, responsiveness stress and CI per checks.md.

## Risks and edge cases
UV V inversion, absent neighbours, renderer sampler limits, stale textures and unsupported semantics must be visible. Keep all work outside the frame loop.

## Documentation to update
changelog.d/1109-godot-material-translation.md

## Outcome
Three CPU source/reference checks pass with py tools/ll125/tests/1109/reference.py. Independent CPU verification caught an absent detail mask defaulting to full weight. Corrected and rechecked against ADR 0215. Hub must verify the sender contract, resource reload and actual Forward+ and Compatibility pixels. The adapter accepts a constant adjacent colour for seam shading. Full neighbour PBR and displacement require prior baking.
