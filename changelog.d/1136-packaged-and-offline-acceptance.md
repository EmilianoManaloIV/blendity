## 2026-12-22 (round 1136): Check offline receiver observations twice

**Asked:** Verify packaged games and saved Blender scenes with Blendity closed.

**Added:** A scratch runner records build and isolation logs, hashes package contents and compares both fresh launches with pinned receiver state and local callback expectations.

**Checked:** Synthetic Python subprocess controls only. Native package, reopen and joined regression checks remain with the Hub.

<!-- tools/README.md -->
after: |---|---|---|
| `ll125/offline/run.py` | Compare two offline launches against saved expectations (round 1136) | See `tools/ll125/offline/README.md` |
