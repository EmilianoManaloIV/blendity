## 2026-12-21 (round 925): Endurance memory reports

**Asked** Make memory growth in a two-hour editing run easier to verify.

**Changed** An offline tool checks the completed run and reports median memory by interval, peak memory, sampling gaps and recorded Console history counts. It leaves the original files unchanged.

**Checked** Recalculated the earlier Windows run independently. Both methods found a 58.56 MiB rise in median resident memory. That run lacks Console counts, so the report flags the missing evidence.
