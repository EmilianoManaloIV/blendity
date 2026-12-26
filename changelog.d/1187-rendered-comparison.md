## 2026-12-25 (round 1187): Compare rendered material assignments

**Asked** Compare rendered material assignments for Live Link.

**Changed (task 1187)**
- Check triangle bindings, corner UVs, source texels and displayed pixels against matched references and flat controls across slot swaps, saves and restarts.

**Checked** The focused material group passed on Windows. Joined editor and receiver checks remain pending.

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| Compare rendered material assignments | src/editor/artist126/material/a126_material_comparison.h | Check triangle bindings, corner UVs, source texels and displayed pixels against matched references and flat controls across slot swaps, saves and restarts. |
