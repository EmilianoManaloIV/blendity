## 2026-12-25 (round 1156): Pin the 1.2.5 Live Link baseline

**Asked:** Retain the last verified 1.2.5 source and bridge identities and a repeatable Live Link comparison.

**Added (task 1156, ADR 0056)**
- Verify the pinned Git revision, VERSION and all four bridge trees. Inventory the scratch executable and packages by SHA-256 and check their recorded digests before reuse.
- Record the room edit, reconnect, saved-state and timing procedure in stress/artist126/baseline/README.md.

**Checked:** Source and all four bridge pins passed. Seven focused unit tests passed, including digest drift, incomplete inputs and repository selection with inherited Git context. The Hub holds the real package inventory and four-receiver timing runs.

<!-- tools/README.md -->
after: | `perf_suite.py --explain` |
| `artist126/metrics/a126_baseline_pin.py` | Verify the immutable 1.2.5 Live Link source pins and inventory the scratch baseline executable and four bridge packages. | `py -B tools/artist126/metrics/a126_baseline_pin.py source` |
