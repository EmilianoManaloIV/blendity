## 2026-12-25 (round 1270): Transfer lighting probes to compatible Live Link destinations

**Asked** Let artists create reflection probes in Lighting and share probe settings and compatible bakes.

**Changed (task 1270, ADRs 0097, 0211 and 0214)** Live Link checks the destination offer, lighting policy and bake provenance. Unity defers provisional Light Volume data until a verified replay. Godot receives placement for groups of up to 4,096 points and keeps its previous group for larger replacements.

**Checked** Windows MSVC and Clang syntax checks covered six production units. An isolated Windows harness checked volume routing, fallback policy and capability binding. Full editor and receiver runs remain with the Hub. Geometry stress does not apply to probe transfer.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Add reflection probes from Lighting. Live Link shares probe placements and compatible bakes according to project and object lighting settings.
