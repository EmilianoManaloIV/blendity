## 2026-12-23 (round 1118): Blender light units and probe metadata

**Asked:** Map light power, shape, shadows, world orientation and probe intent to EEVEE and Cycles.

**Changed (task 1118, ADR 0055)**
- Convert negotiated lights on the existing managed object. Report assumed units, approximate range and shadow differences. Retain the legacy world when an HDRI asset is unresolved.
- Keep probe descriptions as metadata and recommend local EEVEE recapture or Cycles path tracing. Preserve local light edits on replay.

**Checked:** Isolated Python conversion and receiver tests. Joined Blender checks remain with the Hub. No geometry changes.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
Blender Live Link reports assumed light units and keeps unsupported probes as metadata.

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `photometry.light_plan`, `photometry.receive` | `bridges/blender/blendity_livelink/photometry.py` | Convert negotiated light and world data on managed Blender targets and retain probe metadata (task 1118). |
