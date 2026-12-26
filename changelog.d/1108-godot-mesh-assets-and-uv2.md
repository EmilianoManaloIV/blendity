## 2026-12-22 (round 1108): Godot keeps lightmap UVs on linked meshes

**Changed (task 1108)**
- Godot reads the second UV channel and supplied tangent signs per corner. Tangent directions follow deformed surfaces. Invalid channels and incomplete or nonfinite deformations leave the displayed mesh in place.
- A receiver can reuse static ArrayMesh resources for identical GLBs while each instance keeps its own material overrides and children.

**Checked** — Sender layout and receiver interface inspected. Joined Godot scene reload and export checks pending.

<!-- README -->
after: Godot Live Link can replace static compound collision
Godot Live Link preserves supplied lightmap UVs and tangent signs on linked meshes (round 1108).
