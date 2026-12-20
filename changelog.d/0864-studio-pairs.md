## 2026-12-20 (round 864): Paired Studio comparisons

**Asked:** Compare candidate performance with repeated baseline controls.

**Added (task 0864):** Alternate run order, compare work and output evidence, and rank operations by median cost with slow samples, CPU and memory.

**Checked:** Synthetic receipts cover reversed pairs, output drift, copied slot commands, conflicting worker counts and missing project directories or markers. Native comparisons await the reserved window.

<!-- tools/README.md -->
after: | `perf_suite.py`
| `studio_pairs.py` | [Compare Studio CPU probes](../docs/tasks/0864-studio-pairs.md) with repeated baseline controls | `py tools/studio_pairs.py DIRECTORY audit` |

<!-- docs/PERFORMANCE.md -->
after: # Performance, limits and efficiencies
[Paired Studio comparisons](tasks/0864-studio-pairs.md) preserve work checks and separate baseline variation from candidate deltas.
