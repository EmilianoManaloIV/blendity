## 2026-12-20 (round 872): Registered stress coverage

**Asked:** Account for every stress workload on the reviewed release build.

**Added (task 0872):** Read the native registry, isolate requested sections and check the raw progress markers and reports. Preserve indented CSV labels and accept horizontal whitespace before progress markers. Separate rates, counts and vertex group checks from durations. Rank timing rows and preserve budget and regression findings.

**Checked:** Offline fixtures cover overlapping selectors, missing reports, skipped hardware, quick runs, completion markers splitting console notes, mismatched CSV rows and thread counts, unmatched timings and problem counts in tables and notes. All 67 sections ran on full Windows and reduced Linux. Both audits require review for outstanding findings and incomplete hardware coverage. Supplemental tests checked Godot materials, stair support, lighting, motion and recovery. Three visible mirrors stayed within the two-capture limit across 3,744 headless CPU draws.

<!-- tools/README.md -->
after: | `perf_suite.py`
| `studio_stress.py` | [Full registered stress coverage](../docs/tasks/0872-final-stress.md) and offline report checks | `py tools/studio_stress.py DIRECTORY list` |

<!-- docs/PERFORMANCE.md -->
after: # Performance, limits and efficiencies
[Final stress coverage](tasks/0872-final-stress.md) inventories named sections and retains incomplete evidence and review flags.
