## 2026-12-15 (round 820): Keep authored box surfaces in native Blockouts

**Asked:** Preserve UVs and corner colour during Field assembly while respecting seams and material classes.

**Fixed (task 0820, ADR 0176):** An isolated referenced rectangular mesh with a proven affine chart on a side carries that side's UVs and render corner paint to the finished mesh. A triangle seam inside a merged side leaves that channel on its default. Adjacent sides can have distinct charts.

**Checked:** See task 0820 for the assembled Field fixture and fallback controls.

<!-- README -->
after: stairs, arches and columns; SketchUp-style drawing and Push/Pull.
Isolated referenced mesh boxes can keep authored side UVs and corner paint on the Field path.

<!-- docs/ARCHITECTURE.md -->
append:
## Blockout Field surface attributes

| Entry point | Source | Purpose |
|---|---|---|
| `blockout::Faces::field_operands`, `blockout_finish_mesh` | `src/scene/blockout.h`, `src/scene/blockout_object.cpp` | Identify an isolated Field operand by snapshot index and output face range, then verify each source rectangle before sampling its corner attributes. |

<!-- docs/USABILITY.md -->
after: | A cutting box could not be drawn on a face of a Blockout
| Isolated referenced boxes lost authored UVs and paint in Field assembly | Fixed for certified affine charts on rectangular sides (task 0820). |
