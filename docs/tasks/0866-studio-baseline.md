# 0866: Studio CPU workload baseline

- **Status:** in review
- **Authorization:** Owner-approved performance baseline, assigned by the Hub. The Hub schedules measurements.
- **Requirements:** R-01 through R-06, Q-01, Q-04, Q-05
- **Decisions:** ADR 0056, ADR 0123
- **Implementation:** Assigned benchmark implementer, independent verification through the Hub
- **PR:** [#547](https://github.com/EmilianoManaloIV/blendity/pull/547) and [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Identify expensive operations in project entry, direct editing, drawing, packing, import and procedural previews with reproducible work sizes and correctness checks.

## Scope
- In scope are synthetic CPU fixtures and measurements on a disposable project, plus review of the earlier Draw candidate evidence.
- Exclude product edits, GPU work, owner projects, storage cache eviction and performance thresholds.

## Likely files
- tools/bench/0866-studio.cpp and tools/bench_studio.py
- tools/test_bench_studio.py and changelog.d/0866-studio-baseline.md

## Acceptance criteria
1. Separate first process access from warm reopen and label cache limits.
2. Exercise mesh input, a Draw stroke, procedural close-ups, UV packing and local import. Report frame or operation wall time, CPU and peak resident memory where available, plus work counts and correctness evidence.
3. Reject failed, absent and incomplete records. Keep process-wide peaks distinct from per-operation measurements.
4. Keep historical correctness evidence separate from controlled timing. Preserve exact build and command identity.

## Tests and checks to run
Use synthetic parser tests for missing, malformed and failed rows. Check whitespace and changelog folding. The Hub builds against the matching engine and runs the isolated CPU workload in an exclusive window on Windows and Linux. No editor or geometry changes require new geometry stress comparisons.

## Risks and edge cases
Headless frame time omits display latency. Thread CPU excludes background work. Cached reads and filesystem state may affect even a fresh process. Short intervals can round to zero. A failed fixture cannot support a performance claim.

## Documentation to update
Add a round fragment with tools and performance references. Keep reproduction instructions and evidence here.

## Outcome
Three fresh Windows passes completed in the reserved CPU window. All 93 measured rows passed their fixture checks. Linux execution, independent review and CI remain with the Hub.

### Baseline and boundaries

Windows 11 build 26300 on a Ryzen 9 5900XT. MSVC 14.51 x64, full libraries including RTC, optimized without LTCG, four requested threads. Each pass starts separate processes for seeding, project and edits, Draw, UV, shading and import. Counts pool samples across the three passes. The largest observed wall time is a sample maximum. This is a fixed-order baseline with no speedup claim.

| Operation and work per sample | Samples | Median wall ms | Max wall ms | Median caller CPU ms | Median process CPU ms | Max process peak MiB |
|---|---:|---:|---:|---:|---:|---:|
| First project open, 7 objects | 3 | 27.393 | 28.053 | 31.250 | 78.125 | 76.090 |
| Warm reopen, same project | 3 | 22.530 | 22.601 | 31.250 | 78.125 | 99.465 |
| Extrude 3 of 50,176 faces plus frame | 3 | 32.847 | 37.143 | 31.250 | 140.625 | 175.758 |
| Adjust extrusion plus frame | 3 | 22.988 | 28.168 | 31.250 | 109.375 | 208.617 |
| Draw pen move frame | 48 | 0.642 | 0.860 | 0 | 0 | 58.570 |
| Draw pen release frame | 3 | 0.742 | 0.835 | 0 | 0 | 58.672 |
| Standard, 10,000 UV islands | 3 | 3.034 | 3.043 | 0 | 0 | 17.578 |
| Quick, same islands | 3 | 0.978 | 1.114 | 0 | 0 | 17.625 |
| Compact, same islands | 3 | 2.865 | 2.960 | 15.625 | 15.625 | 17.707 |
| Bricks image, 1920 x 1080 | 9 | 144.389 | 145.542 | 140.625 | 562.500 | 58.863 |
| Bricks live, 1920 x 1080 | 9 | 306.978 | 313.869 | 312.500 | 1203.125 | 66.797 |
| Local OBJ decode, 20,000 triangles | 3 | 35.817 | 36.070 | 0 | 0 | 15.922 |

GetThreadTimes measures only the calling thread. GetProcessTimes includes workers, but does not attribute work to individual workers. Windows counters here advance in coarse increments of 15.625 ms. Zero medians are unresolved CPU time, including OBJ decode. PeakWorkingSetSize is cumulative since process creation, including setup and earlier operations in that route. Avoid attributing the entire peak or an increase in peak directly to one operation.

- [Project entry](../../src/core/project_files.cpp) and [scene landing](../../src/editor/editor.cpp) run synchronously in an initialized 900 x 600 headless editor through one CPU frame. Cold means first entry in a fresh process. A separate seed process wrote the scene, so filesystem caches can be hot. Excludes application startup, background queues and presentation. Renaming the loaded sphere before reopening verifies it was reloaded. Both loads restored 50,176 faces.
- [Editor round 185](../../tests/test_editor.cpp) supplies the extrude and Adjust Last commands. In all three passes the adjustment moved five of 49,927 vertices with unchanged topology. One Undo restored the original mesh and positions. These command-to-frame times do not measure a continuous pointer drag. Both exceed 16.7 ms, warranting separate operator and redraw measurements.
- [PadRig](../../tests/test_sketch.cpp) supplies the Draw route. A 240-pixel synthetic Marker stroke on a 1600 x 900 layout produced one stroke with at least two points. The move samples belong to three strokes. No physical pen or display was involved.
- [UV fixture](../../tools/bench/0838-uv-pack.cpp) produced 49.82%, 42.63% and 53.02% summed tile area respectively in all three runs. UV length, bounds and positive total area were checked. These checks do not prove absence of overlap.
- [Deferred Bricks close-up](../../stress/stress_main.cpp) rendered one warmup and three measured frames per mode per pass. Each nonuniform image matched its own warmup buffer byte for byte. The live median was 2.13 times the image median. This misses the two-times target and merits investigation before broader editor optimization.
- [OBJ import](../../src/scene/import.h) read a generated 10,201-vertex grid and returned all 20,000 triangles. Timings include file reading and decoding, excluding asset publication and viewport redraw.

### Reproduce and verify

Compile [the standalone driver](../../tools/bench/0866-studio.cpp) with the same defines and flags as the stress binary. Link it in place of stress_main against the matching engine objects, adding psapi.lib on Windows. Keep the matching runtime libraries available beside the probe or on its runtime search path. In a reserved quiet window run from the repository root with an existing scratch parent and a new output directory.

```text
py -3 -B tools/test_bench_studio.py
py -3 -B tools/bench_studio.py C:/blab/0866proof/probe.exe C:/blab/0866proof/run1 --source db082145f898d3f8471d98742c5fa4f6f972e68e
```

The runner creates isolated project, preferences, trash, cache and temporary folders, saves each process log, validates exit status, work counts, order and success markers, and records all raw samples and executable SHA-256 in results.json. Six synthetic tests passed, including rejection of truncated and malformed evidence. The source identity is supplied by the operator.

Earlier pre-review evidence under C:/blab/0866cpu includes build.bat, build.log, objects.rsp (360 engine objects), run1/0 through run1/2 and run1/results.json. The read-only p12rtc bank used the 1.2.0 voter overlay. Comparing its src and stress to db082145 matched, with the untracked collab_voter_queue.h checked separately. The compile reported the existing mesh.h:621 constant overflow warning. Probe SHA-256 5ac903c7217c783da8b80af57b4feb4126796408dd5be4dfcc1787a9132c1954. Results SHA-256 15472e93cc11d16a71467b224341b7b2f4824d2446e833880034b823e6cd564f.

Earlier #545 scratch evidence in C:/blab/studio-check/a12/rtc/rtc/sketch.log lines 1-2 and assets.log lines 281-282 covers Draw controls and procedural correctness. The groups passed 542 and 3,834 checks respectively. The same early rtc-run.log records a failing editor group. [0844](0844-atelier.md#outcome) records the later joined checks. None of those group runtimes measures the operations above.

### Stronger pre-0856 acceptance checks

The original 93 rows remain historical measurements. Independent review identified that a disabled live path could still produce a stable frame and an unchanged adjustment could pass the face-count check. Before using this benchmark as the 0856 visual baseline, require different image and live pixels, record a SHA-256 per mode and a differing-pixel count, and compare repeated passes and candidate runs with the same reference. Require adjustment to move vertices without changing topology and one Undo to restore the source mesh. Validate missing, duplicated, unchanged and drifting evidence offline. The 2,073,600 work count is render target area, not measured texture evaluations.

The revised probe records SHA-256 over the native byte order of each full 32-bit display buffer after the timing loops. The runner retains the two hashes and the differing-pixel count in the top-level pixels record. The first pass establishes the pair and each later pass must reproduce it. To test another build, use a new output directory and add `--reference <approved-run>/results.json` to the command above. Require a matching platform and build settings. The original 0866cpu/run1 lacks hashes and cannot serve as this reference. Six synthetic tests passed, including deliberately identical images, changed reference data, zero moved vertices and a second Undo. Native verification passed on the first attempt with probe revision 06c5f8f6 linked against the same engine bank. The table above reports this stronger run only. No comparison of timings between probe revisions is intended.

### Reference for 0856

Use `--reference C:/blab/0866proof/run1/results.json` with the same target and conditions. Each of the three fresh shading processes reported 1,280,208 differing pixels out of 2,073,600. The image and live hashes each repeated across all three processes. For display parity, the two mode hashes and difference count must match the reference. Performance comparisons still need their own controlled paired runs.

| Item under C:/blab/0866proof or display mode | SHA-256 |
|---|---|
| run1/results.json | 6c1f9b58d60da9a6bd81cd97edbdf18ebf117ec24c996496cb80e956db2d7fe0 |
| probe.exe | 58798af50389923162da56a84c8c50ecb72c8d0dcbd97305f1a779d2c8e0e690 |
| objects.rsp | 7769684ca11f0feda4d047a18bf877365d28403135993bcc19e6905b5c2d01be |
| build.bat | 5ef049bb05636136e56a7f688c08beee4f797bf4ae0ca9281b01878d42fe0f6a |
| Image | e8a834163fd226c6cda1dda8c2aa4853fca307434d073e9fa5d36df6989b7c85 |
| Live | 8776107ed037934aaf1cb5c8c72a41c7aa2765db3ae4acab058056765cf59536 |
