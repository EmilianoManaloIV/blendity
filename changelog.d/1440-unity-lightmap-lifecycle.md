## 2026-12-27 (round 1440): Defer Unity lightmap cleanup during scene replacement

**Asked:** Prevent a Unity 2022 crash when the transfer checker creates its next scene.

**Fixed (task 1440)**
- Unity scene callbacks now schedule lighting work for a later editor pass with a loaded active scene. Opening or creating a single scene discards the previous lightmap ownership records.
- Additive reopen processes unused trailing pages before restoring saved bindings. Lighting work waits for an active bake to finish and preserves native lighting data.

**Checked:** 25 simulated lifecycle checks, 8 transfer controls and 7 Unity gate checks passed. The package and replay tests compiled against Unity 2022.3 and 6000.6. Hub still needs to run the native transfer and replay suites.
