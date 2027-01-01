## 2026-12-31 (round 1640): Exercise decal transfer in the four native receivers

**Asked:** Verify transparent wrapped geometry and projected UV textures in the native tools using isolated projects.

**Added:** A replay harness for both outputs with a bent test mesh, an asymmetric image and unmodified material user. It also consumes actual saved scene packets and compares placement, movement and removal. Blender and Unity capture native camera views.

**Checked:** An initial capture exposed a missing moved texture and mirrored image. After sender repairs, Godot 4.7.2 passed 45 capture checks. Blender 5.2.2 and Unity 2022.3.22f1 displayed the four quadrants in source order. Unreal 5.8 passed the socket replay with three deferred texture warnings. The receiver harness covered one captured planar case and the synthetic bent mesh. The full projection and PBR matrix still needs native evidence.

**Checked again:** The corrected capture omitted the empty projector. In the final headless replay all four receivers passed, including 42 Godot assertions. Unity, Blender and Godot verified three objects on placement and two after removal.
