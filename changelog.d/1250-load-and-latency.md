## 2026-12-25 (round 1250): Live Link load and latency evidence

**Asked:** Compare every performance profile with solo and simultaneous receivers, slow consumption, and interrupted edits during large transfers.

**Added (task 1250)**
- A read-only capture plan and analyzer for the 1.2.6 receiver matrix. It reports per-destination frame latency, final comparisons, and resource use, and lists incomplete live coverage.

**Checked:** Sixteen offline Python tests exercise the trace contract, evidence failures, capture matrix, and read-only CLI. Joined runtime measurements await the Hub's capture window.

<!-- tools/README.md -->
after: | `perf_suite.py --explain`
| `artist126/perf/a126_perf_report.py` | Plan and report Live Link load trials across profiles and four receivers. | `python -B tools/artist126/perf/a126_perf_report.py --plan` or give it the run manifest and captured JSONL files. |

<!-- docs/PERFORMANCE.md -->
append:
## Round 1250 — Live Link load and visible latency

The [capture guide](../tools/artist126/perf/README.md) covers the workload matrix, evidence fields, and per-destination timing and final accuracy checks.
