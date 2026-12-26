## 2026-12-25 (round 1338): Unity scene-linear evidence ingestion

**Asked:** Distinguish native URP float captures from display-only exports.

**Changed (task 1338)** The visual collector checks native image hashes, camera matrices, source settings and URP pass observations. It keeps unlocked captures as diagnostics.

**Checked:** Focused Python checks and read-only Mansion replay. Editor, GPU, joined qualification and human review remain pending. Offline tooling has no editor stress path.
