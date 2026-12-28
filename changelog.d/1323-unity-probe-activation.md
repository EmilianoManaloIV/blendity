## 2026-12-25 (round 1323): Verify Unity bake probe scene activation

**Asked:** Fix the eligibility probe that stopped before testing static mesh selection on Built-in, URP and HDRP.

**Fixed (task 1323)**
- Skip redundant scene activation and check the active scene before creating the probe object. Abort if the wrong scene remains active.

**Checked:** All 16 bake harness tests passed, including five simulated activation and cleanup cases. In-memory C# diagnostics passed against Unity 2022.3.22f1 and 6000.6.7f1. All three previous successful scratch retries used the same probe source after newline normalization. Fresh joined editor runs remain with Hub. Geometry stress does not apply to the harness.
