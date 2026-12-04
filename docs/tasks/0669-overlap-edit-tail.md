# 0669: Measure overlap display work after repeated modeling edits

- **Status:** in review
- **Authorization:** The owner approved task 0669 in the Blendity Hub. Any new architectural decision retains its separate approval gate.
- **Requirements:** R-05, Q-01.
- **Decisions:** ADR 0040 governs exact results, automatic checking and immediate explicit checks. ADR 0162 covers the measured scheduling case. The owner approved it on 2026-12-03.
- **Implementation:** Editor implementer, separate test engineer and independent reviewer. The Hub owns the quiet timing window.
- **PR:** Pending. Targets main.

## Goal

Recover interactive redraw time around repeated dense edits while preserving current overlap feedback and immediate explicit tools.

## Scope

- In: Measure the automatic overlap refresh and display path using the same generated Extrude Individual fixture as task 0668. Attribute the work to retained results, foreground cache preparation, background scans, or ring and line drawing. Change the smallest measured cause.
- Out: Disabling the default overlay, reducing output fidelity, delaying explicit overlap commands, changing Extrude Individual, or modifying the general job scheduler.

## Likely files

- `src/editor/zfight.cpp` and the existing editor wakeup path if the automatic refresh needs a bounded deferral.
- `tests/test_modeling.cpp` or `tests/test_editor.cpp` for the changed behavior, and `changelog.d/0669-overlap-edit-tail.md`.
- Use scratch-only counters and generated data for initial diagnostics.

## Acceptance criteria

1. Record key, cache hit, foreground preparation, scan launch and completion, overlay drawing, edit frame and follow-on frame intervals. Report both active work and wall time. Repeat in opposite executable orders on two distinct cores, under the 8 GiB ceiling and with zero swap.
2. Keep the displayed pairs equal to the reference for current geometry. Exercise repeated Extrude Individual, undo/redo, movement and a rapid project or object change. Verify that an older job cannot replace the current result, that present overlays show no stale pairs, and that explicit Select, Merge and console checks retain immediate semantics.
3. Require a repeatable decrease in repeat-edit p95 without moving the slowdown to the completion frame. Bound time to current feedback after the final edit and report it alongside p99. Compare smaller meshes and cache-hit controls. Keep the current implementation if attribution remains uncertain or the tradeoff fails.

## Tests and checks to run

- Compare source-equivalent controls with overlap enabled and the disabled diagnostic. Use three or more fresh processes in each order and log time until the current overlay appears.
- Run local Windows and WSL modeling and editor groups, relevant stress sections and the full hosted suite.

## Risks and edge cases

- The overlap display switch skips both service work and drawing. Its timing delta alone cannot identify the cause.
- Rapid edits increase the chance of stale results. Reuse the current content key and keep the reference answer.
- Deferring work can reduce edit-frame time while increasing completion latency. Measure both before accepting a change.

## Documentation to update

- Record timing evidence, the exact chosen behavior and rejected hypotheses here. Add the round fragment for any retained product change.

## Outcome

Task 0668's paired 5,000-face fixture isolated a slowdown to the default overlap-display path. Repeat-redraw medians rose from 34.9–35.3 ms to 54.6–56.3 ms. With display disabled, the six diagnostic redraws were 33.0–33.7 ms on stock and 31.0–33.7 ms on the candidate. All six saved mesh payloads matched. The candidate can dispatch the second edit while the first scan is still active. Phase-specific attribution remains to be measured. [Task 0668](0668-batch-extrude-individual.md) · [Overlap decision](../decisions/0040-overlap-check-reused-local-background.md) · [Refresh and draw](../../src/editor/zfight.cpp)

### Quiet trace results

Both immediate and idle modes kept the overlay enabled. The idle control inserted 36 paced steps between undo and the repeated edit, nominally about 250 ms. In both run orders that interval drained the previous worker before the repeated action. Each run also measured background, foreground and draw phases independently.

| 5,000 selected faces | Immediate repeat | Idle before repeat |
|---|---:|---:|
| Repeat redraw medians in the two orders | 52.2 and 41.3 ms | 29.9 and 29.8 ms |
| Prior worker overlap with the repeat redraw | 37.55–52.37 ms, 6 of 6 | 0 ms, 6 of 6 |
| Current overlay reached the draw path after action marker | 133.11–160.28 ms | 110.66–112.86 ms |
| Current-result publication frame | 7.48–8.18 ms | 7.49–7.62 ms |
| Follow-on frame work p99 | 7.63–8.46 ms | 7.42–8.22 ms |

The disabled-overlay control's median repeat redraw was 30.8 ms. The untraced enabled control's median was 52.8 ms. Foreground refresh was at most 0.28 ms during the six immediate redraws. There were no overlay draw spans in those frames. Completion still exceeded the 6.94 ms budget. The idle control measures the effect of draining a worker and includes the stated added pause before the new input.

All 54 saved mesh blocks matched within fixture size across modes. The 1,000-face fixture exposed different work: the foreground check took 12.66–13.59 ms and overlay drawing took 6.10–6.42 ms. The idle control did not remove those costs. The trace ran on the same host under the two-core, 8 GiB, zero-swap constraint. Exact displayed pair parity and physical presentation cadence remain separate gates.

Raw records: `on-trace-joined-{a,b}-r2`, `idle-trace-joined-{a,b}-r2`, `off-trace-joined-a-r2` and `on-plain-joined-a-r2` under `D:/Blendity-agent-scratch/0669`. The trace child completed successfully with zero taint in `0669-overlap-abba-r2.log`. The subsequent supplemental asset probe was stopped after it reported its Materials and Textures cases.

[ADR 0162](../decisions/0162-coalesce-heavy-edit-overlap-scans.md)

The quiet run repeated the paired comparison with the project, preferences, cache and exports under native WSL storage. Immediate repeat-redraw medians were 50.8 and 45.6 ms. Idle-control medians were 31.9 and 30.6 ms. Prior work overlapped the immediate redraw by 39.74–53.48 ms. The idle control overlapped only about 1 ms with the new check, and all dense mesh payloads matched the first run. The native runs are indexed in `native-overlap-location.txt`. The container used the same two core IDs, 8 GiB and zero-swap profile.

The pinned pre-change release passed the focused correctness controls on Windows and WSL Linux. The overlap-reference filter passed 35 checks per platform, covering exact pairs, stale-worker suppression, local drag updates and undo. The explicit found/shown/selected/merged filter passed four checks per platform. These are pre-change controls to rerun on an approved candidate. They do not verify the proposed scheduling behavior. Raw logs are in the scratch evidence directory under `0669/approved-baseline-windows` and `0669/approved-baseline-wsl`.

The dependency-free Windows candidate passed all 57 focused checks after the fixture switched from loose marker vertices to surface marker quads. Extrusion removes loose vertices, so the original markers did not create distinct results. The revised test verifies different exact pair sets, deferred request replacement, active-worker staleness, pending Count, Select and Merge, and completion when the Scene and panel are hidden. The first run also found that the existing Face Mode selector overwrites its output during mode conversion. Task 0675 tracks that separate route. The scheduling regression continues to verify exact selection in Vertex Mode while a check is pending.

### Paired candidate timing

The stock/candidate/candidate/stock trace used native WSL scratch, two distinct cores, 8 GiB, and zero swap. The six immediate repeats for each build produced identical saved mesh blocks within each fixture size. There were no censored results or interfering build and test processes. These are pooled p95 results for redraw, readiness and the completion frame, with p99 for follow-on frame work.

| Selected faces | Repeat redraw, stock → candidate | Current result ready | Completion frame | Follow-on frame work |
| --- | ---: | ---: | ---: | ---: |
| 100 | 11.20 → 10.18 ms | 8.97 → 8.17 ms | 11.21 → 10.14 ms | 2.70 → 2.72 ms |
| 1,000 | 39.83 → 35.70 ms | 31.56 → 28.25 ms | 39.82 → 35.68 ms | 10.73 → 8.36 ms |
| 5,000 | 62.88 → 30.93 ms | 186.00 → 163.65 ms | 8.95 → 7.78 ms | 10.13 → 7.95 ms |

For 5,000 faces, repeat-redraw p95 fell in both orders, from 64.57 to 30.38 ms and from 53.66 to 30.96 ms. A previous worker overlapped all six stock redraws and none of the candidate redraws. In the order where stock feedback arrived sooner, the candidate reached the current result in 163.71 ms versus 154.78 ms. With the prior worker drained before the repeat, candidate and stock redraw p95 were close, 32.16 and 32.06 ms. The candidate's result readiness in that idle control rose from 116.07 to 165.02 ms. The delay is the cost of deferring a fresh heavy check. The idle runs did not exercise a cached hit, which needs a separate warmed path. Plain runs with trace recording off gave a 5,000-face redraw p95 of 31.98 ms for the candidate and 49.82 ms for stock. The improved redraw and follow-on tail still exceed the frame budget in the dense fixture.

The raw comparison is `0669-candidate/blendity-overlap-0669-candidate.iKM1K0KX/comparison.json` under the scratch evidence directory. The candidate passed 32,976 modeling and 4,469 editor checks on dependency-free Windows. The ordinary WSL app and tests built, and all 57 focused, 32,976 modeling, and 4,447 editor checks passed on WSL. The optional-library Windows build on the PR #520 stack passed 57 focused, 35,299 modeling, and 4,488 editor checks. The WSL app and tests rebuilt on that same stack and passed 57 focused, 32,976 modeling, and 4,447 editor checks. Hosted checks remain pending.

The separate warmed-cache control waited for an exact result, undid the edit, and redid the same keyed geometry. Across four stock and four candidate runs per size, every Redo restored the warmed key and matched the saved mesh and pair counts. Neither build launched or recomputed any overlap work during the Redo observation. For 5,000 faces, cache-hit readiness was 13.83–14.64 ms on stock and 13.18–14.09 ms on the candidate. For 100 faces it was 5.48–5.63 ms and 5.54–5.72 ms respectively. The trace verifies the content-cache route and pair counts. The modeling test verifies the exact pair sets. The raw comparison is `0669-cache-hit/blendity-overlap-669-cache.qpGravy4/comparison.json` in scratch.

The paired ordinary `--quick --only editor` stress runs also completed. The 1,500-frame robustness pass consumed the same 2,674 events and ended at six objects in both builds, with zero crashes, stale pictures, or changes missed by the counter. The single stock-first run averaged 3.99 versus 4.36 ms for fuzzed frames. This is a robustness comparison with one order. The repeat-redraw timings above use both orders. Raw reports are under `0669-candidate/ordinary-stress` in scratch.
