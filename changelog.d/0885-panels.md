## 2026-12-20 (round 885): Project and Inspector searches

**Asked:** Avoid repeating list work when panel contents stay the same.

**Changed (task 0885)**
- Project keeps matching file paths between listing or search changes and draws only rows touching the pane. Range selection still includes offscreen files.
- Inspector reuses matching field labels while reading live values. Hierarchy skips a duplicate search conversion.

**Checked:** 133 reduced Windows checks passed including Inspector focus, Project rename and Hierarchy name visits. Joined benchmarks remain open.

<!-- docs/ARCHITECTURE.md -->
after: | `Editor::LastOp`, `run_last_op`, `draw_last_op_panel` |
| `ui::ProjectRows`, `ui::InspectorFilter`, `ui::PanelVisits` (editor/panel_rows.h) | Project caches filtered indices and paths per listing. Inspector caches label matches per query. UI contexts count visits per frame (task 0885). | Filtered lists | Project and Inspector |
