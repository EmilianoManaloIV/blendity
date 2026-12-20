## 2026-12-20 (round 866): Studio CPU baseline

**Asked:** Measure project entry, mesh edits, drawing, procedural texture close-ups, UV packing and import.

**Added (task 0866):** A headless CPU benchmark with isolated scratch projects, work counts, wall and CPU times, process memory peaks and fixture checks.

**Checked:** Three Windows passes yielded 93 samples. Live Bricks took a median 317 ms against 141 ms for the image close-up. See task 0866 for conditions and limits. Six offline tests passed, including rejection of repeated or drifting mode references and unchanged adjustments. No production or geometry changes.

<!-- docs/PERFORMANCE.md -->
after: # Performance, limits and efficiencies
[Studio CPU baseline](tasks/0866-studio-baseline.md#baseline-and-boundaries) covers first and warm project entry, mesh commands, Draw, UV packing, 1080p close-ups and OBJ decoding on Windows.

<!-- tools/README.md -->
after: | `perf_suite.py`
| `bench_studio.py` | [Studio CPU workloads](../docs/tasks/0866-studio-baseline.md) with isolated scratch fixtures and machine-readable results | `py tools/bench_studio.py PROBE NEW_OUTPUT --source ENGINE_COMMIT` in a quiet window |
