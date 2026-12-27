## 2026-12-27 (round 1439): Live Link performance evidence

**Asked:** Keep stale receiver observations and inconsistent texture revisions out of load comparisons.

**Fixed (task 1439)**
- The load report checks every stage across object aliases for each receiver and run. Stale observations make the run partial and exclude it from matched coverage.
- The baseline trace now requires a single revision for both texture payloads, as the sender does. A complex drag with a preview can still advance at release.

**Checked:** 21 performance and 17 baseline trace tests passed. Both CLIs accepted the synthetic control and rejected a stale epoch during upload and a texture revision change with matching readbacks. Native measurements remain with the Hub.
