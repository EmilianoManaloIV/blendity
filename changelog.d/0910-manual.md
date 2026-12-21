## 2026-12-20 (round 910): Compare restored packages and screenshots

**Asked:** Make rollback verification reproducible and explain screenshot differences.

**Added (task 0910)**
- Compare files and RGB pixels in two independent scratch installations. Flag even timing-only differences for review. Record the focused checks and direct face editing instructions in the performance notes.

**Checked:** Four offline tests and a replay of the previous rollback. The 1.2.2 package rehearsal remains open.

<!-- tools/README.md -->
after: | `perf_suite.py` | The performance suite in one command
| `check_rollback_122.py` | Compare independent installation trees and decoded RGB screenshots. See the [verification record](../docs/perf/0910-results.md). | `py -B tools/check_rollback_122.py before restored prior.png after.png` |
