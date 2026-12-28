## 2026-12-25 (round 1182): Live Link shader input translation

**Asked** Compare linked materials against a known sample of their shader inputs.

**Changed (task 1182)**
- Evaluate the source material's linear color, metal, roughness, emission, opacity and tangent normal alongside independent masks or packed occlusion, roughness and metallic.
- Keep the last usable inputs when the source or sample cannot be translated.

**Checked** Windows Clang C++17 passed 39 focused checks. Joined editor, native import and rendered matrix checks are pending.

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| `valid_surface_source` and `translate_shader` | `src/editor/artist126/material/a126_material_shader.h` | Validate source material fields and evaluate sampled shader inputs with separate or packed masks (task 1182). |
