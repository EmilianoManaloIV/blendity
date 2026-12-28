## 2026-12-26 (round 1402): Save the Godot trial scene once

**Asked:** Prevent nested editor frames from repeating the final room save.

**Fixed (task 1402)**
- The trial observer stops processing before calling the editor save API and keeps failed saves terminal.

**Checked:** CPU controls only. Native retry remains with Hub. No product stress workload changed.
