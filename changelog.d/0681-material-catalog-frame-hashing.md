## 2026-12-04 (round 681): Reuse the loaded material catalog until bindings change

**Asked:** Reduce editor frame work in projects with many loaded materials while preserving material renames and asset identity.

**Changed (task 0681, ADR 0164)**

- Reuse the sorted material list between changes to its keys or shared bindings. Run the existing material-name synchronization on every frame.

**Checked:** On two cores with an 8 GiB ceiling and no swap, the median steady frame for 10,000 loaded materials fell from 0.82–0.88 ms to 0.44 ms. The ordered catalog and saved scene matched. See [task 0681](../docs/tasks/0681-material-catalog-frame-hashing.md) for changed-frame and platform verification.

<!-- docs/PERFORMANCE.md -->
append:
## Round 681: stable loaded material catalogs

In the paired 10,000-material test, the median steady frame fell from 0.82–0.88 ms to 0.44 ms after removing the repeated catalog signature. The single-entry control changed by 0.003–0.006 ms. Rebuilding after an actual addition cost more in both instrumented orders. The exact saved scenes and ordered keys matched at all three sizes. [Task 0681](tasks/0681-material-catalog-frame-hashing.md)
