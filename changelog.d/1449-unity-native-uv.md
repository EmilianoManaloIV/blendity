## 2026-12-27 (round 1449): Protect Unity lightmap UVs on ordinary reconnect

**Asked:** Keep the Unity bake intact when reconnect sends the same static surface before a lighting update.

**Fixed (task 1449)**
- Live Link retains the owned mesh and its native UV2 when corresponding triangle corners prove the same surface, including vertex renumbering at seams. Changed geometry still follows mesh replacement. Explicit lighting imports keep their existing checks.

**Checked:** Standalone C# receiver and test compilation and focused CPU controls. Native replay and cold reopen remain with Hub. No geometry stress applies.
