## 2026-12-21 (round 928): Isolate the benchmark test runner

**Asked** Fix the paired benchmark test failure on Linux.

**Changed** The synthetic runner now intercepts only the benchmark tools. Python can query the host processor without sending uname arguments to the probe fixture.

**Checked** All 32 studio tests passed on Windows and Linux, including the evidence corruption checks.
