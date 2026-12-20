## 2026-12-19 (round 842): Six editable finishes and faster close-up Noise

**Asked:** Add ready-made procedural textures and reduce CPU work near textured meshes.

**Changed (task 0842, ADR 0188)**
- Textures > New adds Kiln Brick, Glazed Subway, Awning Canvas, Ripple Silk, Basalt and Rose Quartz.
- Smooth Noise reuses lattice corners across nearby points while evaluating full-resolution live detail.

**Checked:** A four-thread Windows close-up rendered Bricks about 8% faster and Noise about 22% faster by frame time. The captured images matched byte for byte. See task 0842 for scope.

<!-- README -->
after: Textures cards follow paint Undo and Redo (round 639).
  [Six procedural finishes](docs/guides/procedural-finishes.md) add editable brick, tile, fabric and stone patterns under Textures > New.
