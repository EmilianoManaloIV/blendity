## 2026-12-20 (round 907): Explain a slow frame from a local performance log

**Asked:** Identify where a recorded action spent its longest frame.

**Changed (task 0907)**
- Set BLENDITY_FRAME_PHASES=1 before launch for detailed perf marks. The offline report links each action to its log line and separates stalls with no frame. Default recordings keep the existing 5 ms threshold.

**Checked:** Performance suite checks and 30 offline tests passed. Reduced Windows passed 12 native checks per mode.

<!-- tools/README.md -->
after: | `perf_suite.py` | The performance suite in one command
| `perf_suite.py --explain` | Inspect a local recording beginning with perf mark start. Frame phases overlap. | `py -B tools/perf_suite.py --explain <pipeline.log>` |
