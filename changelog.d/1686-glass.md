## 2026-12-31 (round 1686): Keep glass visible through glTF and GLB exports

**Fixed** Glass and Frosted Glass exported as opaque surfaces when their alpha was 1. Both formats now use alpha blending with the Live Link approximation for glass. Clear glass uses 15% opacity and frosted glass uses 37.75%. Lower authored opacity takes precedence.

**Changed** Both formats limit exported roughness to the glTF range of 0 to 1. The source material retains its original value.

**Checked** Task 1686 adds export tests for both formats, glass presets, roughness limits, custom alpha and ordinary materials. The hub records the run results in the task.

<!-- README -->
after:   MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  glTF and GLB exports approximate Glass and Frosted Glass with alpha blending.

<!-- docs/USABILITY.md -->
append:
| Glass and Frosted Glass blocked the view through exported windows. (round 1686) | Fixed | glTF and GLB use the Live Link opacity approximation for default glass and preserve lower artist-set opacity. |
