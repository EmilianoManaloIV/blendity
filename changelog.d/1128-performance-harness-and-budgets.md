## 2026-12-22 (round 1128): Paired Live Link performance captures

**Asked:** Identify slow receivers and the resources affected by each edit.

**Added:** A Python driver protocol and exclusive paired runner retain per-application samples, compare median and p95 measurements and flag proposed budgets.

**Checked:** Synthetic CPU fixtures only. Joined timing, engine counters and responsiveness stress remain with the Hub.

<!-- tools/README.md -->
append:
### Live Link measurements

[Paired performance harness](ll125/metrics/README.md) runs a scripted driver under an exclusive lock and reports per-application samples and budget violations (round 1128).
