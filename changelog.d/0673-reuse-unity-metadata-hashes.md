## 2026-12-03 (round 673): Reuse Unity metadata checks on immediate reimport

**Asked:** Reduce repeated GUID metadata reads during unchanged Unity reimports while continuing to detect same-tick edits.

**Changed (task 0673)**

- Verify previously retained metadata once at the end of a kept-index lookup. Preserve the opening age boundary and fall back to a fresh signature when the current scan cannot safely sign the index.
- A complete metadata miss can reuse its enumeration after rechecking the observed recent files. A backwards clock or incomplete scan prevents signing until a later reliable check.

**Checked:** Four complete 10,000-object cold and warm saves matched exactly. Warm import medians fell at 100, 1,000 and 10,000 objects, with 429.90 to 398.80 ms at 10,000. The first index phase took longer at each scale. The first 1,000-object whole import rose from 77.90 to 85.05 ms in this fixture. The focused same-tick and package-marker tests passed on both native Windows variants and Linux.

<!-- README -->
after: Half-Life: Alyx and CS2 characters retain supported skins, materials and textures.
  Immediate Unity reimport reuses metadata checks after verifying the current asset index (round 673).

<!-- docs/PERFORMANCE.md -->
append:
## Round 673: Unity GUID-index reuse

In the constrained native WSL import fixture, unchanged index medians fell from 1.50 to 1.30 ms at 100 objects, 10.95 to 8.10 ms at 1,000 and 22.55 to 15.65 ms at 10,000. The saved results matched exactly. First-index overhead and first whole-import costs varied by size. See [task 0673](tasks/0673-reuse-unity-metadata-hashes.md) for the paired results and validation boundaries.
