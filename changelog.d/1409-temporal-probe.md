## 2026-12-26 (round 1409): Probe the Mansion shader clock separately

**Asked:** Distinguish recorded time from a shader response to time.

**Added (task 1409)**
- A disposable Path and Unity probe stages separate clock swatches, changes only the shader time, restores it and checks the readbacks against the frozen pilot.

**Checked:** CPU staging and synthetic readback tests. Actual renderer consumption awaits a fresh instrumented build and paired live pilot.

<!-- tools/README.md -->
append:
- [Temporal shader probe](ll125/visual/temporal/README.md) checks a clock-only control separately from the scene.
