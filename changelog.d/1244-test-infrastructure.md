## 2026-12-25 (round 1244): A repeatable reference for artist workflow checks

**Added:** A CPU fixture with ordered triangles, two per-corner UV sets, face slots, same-name RGBA textures in separate folders, and reflection and light probe positions. The checker detects stale snapshots, malformed values and changed or missing fixture textures.

**Checked:** Eight Python tests and the CLI corruption self-test on Windows, including Unicode paths with redirected cp1252 output. The inputs support calibration before receiver and rendered-frame checks.

<!-- tools/README.md -->
after: | `ac123/fixtures.py`
| `artist126/quality/a126_quality_reference.py` | Generate and check the 1.2.6 CPU calibration mesh, corner UVs, face slots, fixture PNGs and probe positions (round 1244). | `py -3 -B tools/artist126/quality/a126_quality_reference.py generate NEW_DIR`; repeat with `check NEW_DIR/reference.json` or `selftest`. After an interrupted write, retry in a fresh directory. |
