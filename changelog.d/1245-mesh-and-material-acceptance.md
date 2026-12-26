## 2026-12-25 (round 1245): Check final mesh and material fidelity across receivers

**Asked:** Compare Live Link geometry, material slots and displayed pixels with a clean import after edits, save, reconnect and restart.

**Added (task 1245):** A read-only patterned-room capture checker for independent and simultaneous renderer matrix runs. It compares final revision, oriented world triangles, corner normals and UVs, material identity, source texture hashes and displayed RGBA against a matched clean import and flat control.

**Checked:** Synthetic checker observations. Hub native and joined matrix verification remains pending.

<!-- tools/README.md -->
after: | `ac123/replay.py`
| [Mesh and material capture checker](artist126/fidelity/mesh.md) | Compare normalized patterned-room geometry and displayed pixels across the four recipients | `python -B tools/artist126/fidelity/mesh.py capture.json` |
