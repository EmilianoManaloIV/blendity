## 2026-12-26 (round 1416): Verify the saved Unreal wall across refresh

**Asked:** Prevent partial box movement or replacement of a saved actor from passing the volume audit.

**Fixed (task 1416)** The disposable probe records root and manual component identity, package metadata and numeric transforms. The reader checks all 66 saved boxes at four checkpoints, both action results, and the two mesh revisions independently of the saved map.

**Checked:** CPU tests exercise 264 position mutations, component replacement, malformed IDs, action errors and package changes. A fresh Hub build and native capture remain required. No production geometry stress path changed.
