## 2026-12-26 (round 1418): Distinguish Godot texture warnings from room results

**Asked:** Investigate recurring Compatibility texture leaks during editor shutdown.

**Added (task 1418)**
- An offline room log check reports texture IDs and bytes by lifecycle. A controlled trial plan distinguishes editor and linked scene skies.

**Checked:** Retained P5 and four-editor logs show the same pair size in two processes. Attribution and native retesting remain open. No production changes.

<!-- tools/README.md -->
append:
## Godot texture shutdown diagnostics

See the [room log check and trial design](artist126/hub/textures1418/README.md).
