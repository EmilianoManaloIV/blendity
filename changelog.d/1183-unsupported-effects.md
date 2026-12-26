## 2026-12-25 (round 1183): Material fallback choices

**Asked** Give each material a choice of Auto Bake, Ask or Closest Native.

**Changed (task 1183, ADR 0211)**
- Route spatial effects to UV baking and identify lighting effects that need an editable native approximation.
- Bind bake approval to a material, source revision and receiver binding. Keep prior output on unavailable capability or missing approval.
- Create the editable fallback from transferable factors and UV maps while preserving the source material.

**Checked** The Windows focused C++17 test passed 32 checks for material preferences, stale or cancelled approvals, missing capability and limits on the editable approximation. Joined editor and receiver verification is pending.

<!-- README -->
after:   MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Material fallback offers automatic UV baking, an approval prompt or an editable native approximation (round 1183).

<!-- docs/USABILITY.md -->
after: | A painted or procedural texture never reached the engines
| A destination shader cannot show all the source material effects. | Choose Auto Bake, Ask or Closest Native per material. The fallback reports effects it leaves out. |

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| `decide_effects`, `closest_native_surface` (`editor/artist126/material/a126_material_effects.h`) | Material fallback classification, revision-bound approval and editable destination factors | Current bound receiver capability and project material preference | task 1183 |
