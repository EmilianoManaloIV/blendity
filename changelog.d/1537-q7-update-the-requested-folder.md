## 2026-12-28 (round 1537): Reversible local Windows folder update

**Asked:** Update the existing Windows distribution after verification and preserve custom files and recovery copies.

**Added (task 1537)**
- The Hub can stage both editor variants beside the destination, check hashes and editor exit, retain the original folder and roll back after failed final checks. Only explicitly managed files may be retired or replaced.

**Checked:** Twelve temporary-folder tests on Windows cover preservation, repeated updates, stale inputs, junctions and hard links, editor wait, interrupted swaps and rollback retries. Geometry stress does not apply to Python deployment tooling. Live installation and launches remain with the Hub.
