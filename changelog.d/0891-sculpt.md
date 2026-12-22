## 2026-12-20 (round 891): Sculpt brush filtering

**Asked:** Reduce work during strokes on dense meshes while preserving brush samples and Undo.

**Changed (task 0891)**
- Sculpt reuses the brush hit lists to filter each symmetry pass. Fully protected vertices skip front-face and brush image checks when sculpting. Mask painting still reaches protected areas.

**Checked:** All 19 focused sculpt checks passed with full Windows libraries. Joined benchmarks remain open.
