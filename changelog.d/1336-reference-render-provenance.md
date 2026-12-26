## 2026-12-25 (round 1336): Bind reference controls to saved renders

**Asked:** Distinguish observed Blendity render settings from visual comparison requests.

**Added (task 1336, ADR 0216)**
- Opt-in headless diagnostics pair saved PNG and OpenEXR digests with the completed CPU job, evaluated camera matrices, local playback state, display transform, available filter descriptors and sampling details. Ordinary renders and file formats stay unchanged.

**Checked:** Focused CPU checks only. Joined editor and render suites, paired captures and cross-renderer qualification remain with the Hub.
