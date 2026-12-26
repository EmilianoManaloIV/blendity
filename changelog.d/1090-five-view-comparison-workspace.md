## 2026-12-22 (round 1090): Compare five Live Link captures

**Asked:** Inspect differences across a Blendity reference and four receivers.

**Changed (task 1090, ADR 0055)**
- Added shared zoom and pan, reference wipe, masked heat, source and receiver diagnostics and JSON export for completed capture sets. Missing, stale or incompatible pairs have no measurements. RGB-only captures omit geometry metrics.

**Checked:** CPU contract checks and independent fixture review. Joined native tests, host capture delivery and visual checks pending.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Live Link's Compare captures panel shows matched views, masked heat and a JSON report when supplied with completed captures (round 1090).

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382` (`tests/test_livelink.cpp`)
| `CompareWorkspace::prepare`, `draw_compare_ui` (`editor/ll125/ll125_compare_ui.cpp`) | Worker compares current frames and retains masked results | Live Link shows five views and copies JSON without local object keys | task 1090 |
