## 2026-12-23 (round 1154): Keep source material names in Unity

**Asked** Check editable Blockout assignments in Unity and fix transfer issues.

**Changed (task 1154)**
- Preserve the original material name when Live Link translates a surface, including when the detailed update omits it. Keep differently named materials separate in the shader cache.

**Checked** All 24 selected Unity tests passed. Live Preview transfers of an editable room, its baked counterpart and reassigned surfaces preserved the source color pixels and face assignments in a disposable Unity project.
