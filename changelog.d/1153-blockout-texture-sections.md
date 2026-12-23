## 2026-12-22 (round 1153): Blockout texture sections and invisible Unity trigger helpers

**Asked** Remove leftover trigger cubes, preserve texture assignments and organize Blockout baking by section.

**Changed (task 1153)**
- Group sibling Blockouts for sequential texture baking and set independent material scales on a Blockout parent.
- Send mesh visibility and texture transforms to Unity. Keep helper meshes invisible after collision removal and preserve local material replacements when reconnecting.

**Checked** All 23 Unity replay tests passed, including trigger removal, late textures, UV transforms and reconnects.
