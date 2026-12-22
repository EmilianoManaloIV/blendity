## 2026-12-21 (round 0933): Auto Colliders reference scenes

**Asked:** Give collision fitting and walkthrough tests the same reproducible geometry and independent answers.

**Added (task 0933, ADR 0196)**
- Generate dimensioned obstacles, a building and a 100-instance edit with fixed visit orders. Compare solid and empty regions, clearance boundaries and movement expectations independently of the fitter.

**Checked:** Windows Python generation and witness checks passed for 30 cases, including five defect controls and bidirectional sweeps. Native suites and stress remain with the Hub for joined verification. No application code changed.

<!-- tools/README.md -->
after: | `perf_suite.py`
| `ac123/fixtures.py` | Generate deterministic Auto Colliders inputs and independent answers (round 0933). See [fixture conventions](../tests/fixtures/ac123/README.md). | `py -3 -B tools/ac123/fixtures.py --generate OUT`, then `--check OUT` or `--self-test` |
