## 2026-12-21 (round 0934): Reproducible Auto Colliders baseline

**Asked:** Establish the cost of previewing, editing and simulating known Auto Colliders on the accepted 1.2.2 build.

**Added (task 0934, ADR 0196)**
- A standalone Windows driver and a Python runner freeze the machine, models, executable hashes and release settings before measuring single and repeated doors and a taper.

**Checked:** Synthetic protocol tests only. Native suites, stress counts, accepted-build measurements and paired comparisons await Hub verification.

<!-- tools/README.md -->
append:
## Auto Colliders baseline (0934)

Use `py -3 -B tools/ac123/bench.py --help` for the freeze, run and summarize commands. See `docs/tasks/0934-baseline.md` for the separate console driver, configuration fields, Hub timing procedure and evidence format. Run `py -3 -B tests/ac123/benchmarks/test_bench.py` for synthetic checks.

<!-- docs/PERFORMANCE.md -->
append:
## Auto Colliders reference protocol (0934)

Compare matched cold and warm previews, manual edits and 90-step Jolt replays on the same machine in a Hub window. The driver excludes five warmups and retains 30 iterations for median and nearest-rank p95. Report process peak working set and part count with each series. Reduced builds leave Jolt unavailable. The protocol supplies no measured release claim.
