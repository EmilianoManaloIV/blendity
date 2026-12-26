## 2026-12-26 (round 1162): Link Live Link edit observations across processes

**Asked:** Measure when a destination first shows the correct preview and when it shows the exact edit.

**Added (task 1162, ADR 0219)**
- Collect same-host input, transfer, revision apply and verified-frame observations under opaque trial and edit identities.
- Merge local JSONL into per-edit byte counts and latency rows. Reject incomplete edits, stale epochs and frames from a superseded preview or exact revision.
- Record the producer observations and same-host clock requirement in stress/artist126/baseline/README.md.

**Checked:** All 24 baseline tests passed, including 17 trace tests for reconnects, overlapping edits and an actual Python subprocess transfer with scripted observations. Native callbacks, rendered frames and receiver timing remain with the Hub.

<!-- tools/README.md -->
after: | `perf_suite.py --explain` |
| `artist126/metrics/a126_baseline_trace.py` | Merge matching Live Link edit, transfer, apply and verified-frame observations across local processes. | `py -B tools/artist126/metrics/a126_baseline_trace.py sender.jsonl receiver.jsonl` |

<!-- docs/ARCHITECTURE.md -->
after: | `ColliderSender` and `collider_snapshot` |
| `stamp` and `summarize` (`tools/artist126/metrics/a126_baseline_trace.py`) | Same-host diagnostic observations join an edit's preview and exact frame by opaque trial, epoch and receiver identity | - | task 1162, ADR 0219 |
