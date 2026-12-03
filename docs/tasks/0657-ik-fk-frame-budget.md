# 0657: Keep IK and FK drags within the 60 fps frame budget

- **Status:** in review
- **Authorization:** Owner assigned the 60 fps goal, authorized Shinano and SideRail as fixtures, and explicitly approved the measured blend-shape optimization for production.
- **Requirements:** R-13, Q-07
- **Decisions:** None needed for the blend-shape lookup. The Play pose-order change is task 0658 and ADR 0158.
- **Implementation:** Hub for cross-cutting profiling and design, with independent testing and review before publication.
- **PR:** Pending.

## Goal

Keep IK and FK handle manipulation consistently at 60 fps on the development machine with a dense humanoid and physics active, including Shinano inside SideRail.

## Scope

- In: real input through the Scene view, Shinano in isolation and inside SideRail, physics-on verification, full frame latency, and the bottlenecks measured on those paths.
- Out: changes to fixture assets or physics fidelity, and unrelated playback optimizations.

## Likely files

- Hub owns this spec, scratch evidence, the timed slot, and `changelog.d/0657-ik-fk-frame-budget.md`.
- `tools/bench_world.py` and `src/editor/perf_script.cpp` own the existing gesture driver and counters. Assign product and test files after attribution identifies the hot path.

## Acceptance criteria

1. Exercise IK translation and FK rotation with real drag events on Shinano alone and inside SideRail. Verify visible deformation and live physics through observable simulation changes during those same drags.
2. Under the agreed desktop rendering configuration, repeat cold and warm gestures. Retain frame counts, worst and percentile times, and presentation timings where available. The first movement and every measured drag frame must meet 16.67 ms. Report release separately.
3. Compare poses, physics results, and undo against the baseline. Preserve rig behavior, physics settings, visual quality, and one undo step.

## Tests and checks to run

- Baseline: the existing windowed posing driver, followed by focused physics-on IK and FK rows. Use the timed-window helper and scratch copies for both fixtures.
- Changes: affected groups and editor locally on Windows and Linux, matching stress rows, and the full CI suite.

## Risks and edge cases

An imported spring component alone does not prove simulation ran. Verify the bound skin, active physics and signal from the tested scene. Check shader and import warm-up separately from cold gesture timing. Preserve the user's ongoing editor session.

## Documentation to update

- Changelog fragment and matched performance evidence. Add an ADR if the fix changes an architectural decision.

## Outcome

Pending baseline and attribution.

The installed editor's SHA-256 matched the Pass 38 package built from the tree now on main. Both source project fingerprints matched before and after scratch preparation. The first clean timed window verified that Shinano alone runs 57 spring chains in Play mode, but the scripts did not reach the Scene gizmos. The SideRail import also requested model-part numbering and Unity exited 198. The initial window does not establish drag FPS. The next run reopens Scene after entering Play and logs each attempted gesture and its physics counters.

References: `tools/bench_world.py` (fixture setup and gesture conventions), `src/editor/editor.cpp` (Play and spring stepping), `docs/perf/0638-dense-rigs.md` (synthetic controls), and scratch evidence `C:/blab/0657-stock.log` plus `D:/Blendity-agent-scratch/0657/{shinano,siderail}/baseline-*.log`.

The second window reopened Scene in Play. Shinano still recorded 57 spring chains per frame and the FK probe no longer refused, but the IK X handle projected off-screen. SideRail still recorded zero spring chains during the samples. Window-wide presentation means are diagnostic only. The next benchmark must require a completed drag, a moved target or bone, nonzero spring-chain work and per-frame samples before recording a pass. Raw evidence is under the same fixture directories as `scene-play-*.log`.

### Baseline with complete gestures

All samples use the stock Windows editor with the Scene view reopened after entering Play. The driver sends 60 real mouse-move frames. It reports the first movement separately from the remaining 59. The window's presentation mean covers frames beyond the gesture and is not used for the 60 fps acceptance check.

| Fixture | Gesture | First move (ms) | Subsequent mean (ms) | Worst move (ms) | Spring chains per frame |
| --- | --- | ---: | ---: | ---: | ---: |
| Shinano | IK | 10.7 | 12.54 | 23.6 | 57 |
| Shinano | FK | 11.3 | 10.94 | 17.9 | 57 |
| SideRail with incomplete model IDs | IK | 12.5 | 16.00 | 31.5 | 0 |
| SideRail with incomplete model IDs | FK | 14.1 | 14.65 | 27.3 | 0 |

These are single observations, with source pose and presentation cadence verification pending. Scratch evidence is in `finite-play-*.log` and the clean timing receipt `C:/blab/0657-finite-play.log`.

SideRail's supplied scratch model-ID table held 290 rows and lacked the 599 IDs for Shinano's FBX. Both copies of the FBX had identical SHA-256 hashes. The missing rows can leave prefab references on a model root without a Bone component, which the spring solver skips. The combined scratch table now contains 889 rows. See `src/editor/unity_scene_ui.cpp` (model targets), `src/scene/unity_scene.cpp` (stripped transforms and PhysBone roots) and `src/scene/spring_bones.cpp` (active-chain criteria).

After adding the matching model IDs, both SideRail gestures recorded 57 active spring chains. Their first, mean and worst movement times were 22.2 / 19.65 / 28.1 ms for IK and 18.3 / 17.58 / 27.1 ms for FK. The timing window reported zero taint. Evidence is in `D:/Blendity-agent-scratch/0657/siderail/numbered-play-*.log` and `C:/blab/0657-numbered-play.log`. All four physics-on rows on stock exceed the 16.67 ms maximum.

For the next measurement, collect per-movement frame duration, actual presenter, presentation delay and the existing stage counters in a bounded opt-in trace. Log outside the timed interval. Validate rig and spring motion separately at controlled fixed times. Source inspection shows the post-gizmo constraint solve is bypassed during Play, so verification will explicitly compare the drawn IK pose to the current input sample. Use `src/editor/perf_script.cpp`, `src/editor/editor.cpp`, `src/editor/scene_view.cpp` and the same-frame test in `stress/stress_posing.inc` as references. In the first corrected SideRail IK run, presentation averaged 6.20 ms, the UI accounted for 7.21 ms, springs 2.79 ms and shape-key hashing 1.49 ms. Those are average and potentially nested costs. Measure the slow frames before selecting which costs to change.

A scratch-only frame probe has been built from the matching full-library object bank. Its build receipt identifies the source revision, replacement translation unit, toolchain and package hash. The probe records 60 movement frames per gesture and defers trace output until the drag has finished. The parser requires the same-frame spring-chain count on every movement. It reports editor work and the interval between frame callbacks separately. That interval does not establish physical display cadence. The existing presenter flag is reset during presentation and cannot identify the presenter after the frame. The parser omits it. A future presenter-specific probe must use successful per-frame present counters or native display events. Each run writes preferences, cache and trash to scratch.

References: `D:/Blendity-agent-scratch/0657/frame-probe/built.json`, `build-frame-probe.py`, `frame-attribution.py`, and `src/editor/editor.cpp` (presentation flag and main-loop pacing). Existing stage counters nest, and pose timing is aggregated across threads. Stock, trace-disabled and trace-enabled single runs are diagnostic checks for overhead, not a precise overhead estimate.

### Per-movement attribution

The clean attribution window finished with eight completed gestures. Each traced run had all 60 expected movement samples, with 57 spring chains on every physics-on frame and zero on every physics-off frame.

| Fixture | Gesture and condition | Mean of moves 2–60 (ms) | 95th percentile (ms) | Worst (ms) | Frames above 16.67 ms |
| --- | --- | ---: | ---: | ---: | ---: |
| Shinano | IK | 9.69 | 15.14 | 16.41 | 0 |
| Shinano | FK | 10.74 | 19.80 | 20.59 | 4 |
| SideRail | IK | 16.45 | 19.46 | 23.82 | 15 |
| SideRail | FK | 15.48 | 20.57 | 25.68 | 5 |
| SideRail | IK, physics off | 12.07 | 16.24 | 26.72 | 3 |
| SideRail | IK, second physics-on run | 16.38 | 20.60 | 24.38 | 11 |

The slow standalone FK frames were 7, 23, 39 and 55. They spent 11.54–12.73 ms inside Scene overlays. The first SideRail IK trace had slow frames with 5.33 ms of scene hashing or 7.38 ms of gathering, and a separate frame with 7.89 ms of overlays. These timings locate costs inside individual frames. They do not yet identify the code that caused the spikes. A physics-off run still had three misses, so compare scoped overlay, draw-data and presentation improvements with full physics enabled. Candidate acceptance requires alternating repetitions and the current-input and visual parity checks above.

Stock and probe-off SideRail IK means also varied from 18.99 to 14.74 ms in their single runs. Keep the unmodified executable in the paired repeats and report host/renderer state. The trace interval includes the windowed runner's startup presenter wait, so it is unsuitable for a displayed-rate claim. Move gesture dispatch after settling the presenter in the next scratch run or use the ordinary editor main loop.

Evidence: `D:/Blendity-agent-scratch/0657/frame-attribution/summary.json` and each case's `measurements.json` and `output.log`. The timing receipt is `C:/blab/0657-frame-attribution.log`.

### Candidate experiment

The first candidate will replace repeated linear blend-shape weight searches with per-call lookup tables for morph-heavy meshes. It will keep the original hash order and first-match semantics, including duplicates, view weights and edits. Small meshes keep their existing lookup path. The candidate is a scratch experiment until equivalence and matched frame timings are established.

The same scratch build will defer the gesture until the ordinary window loop starts after the scene and graphics device settle. The benchmark will sample successful card-present counts and frame intervals, and collect before/after poses separately. Compare this candidate with the original lookup in the same package and alternate order. If hashing improves but the worst-frame target still fails, keep the full target and follow the frame trace to the remaining costs.

The candidate and original lookup ran in the same package using the normal editor loop at a 120 fps cap. Each of the 16 runs completed and recorded successful card submission and 57 spring chains for all 60 movements. A clean timed window and alternating order controlled build interference and order bias. Durations between editor frames do not establish monitor scanout.

| Fixture | Gesture | Mean editor work, original to indexed (ms) | Worst editor interval, original to indexed (ms) | Intervals above 16.67 ms, original to indexed (of 120) |
| --- | --- | ---: | ---: | ---: |
| Shinano | IK | 8.96 to 7.56 | 15.72 to 15.30 | 0 to 0 |
| Shinano | FK | 9.96 to 8.54 | 16.66 to 19.54 | 0 to 4 |
| SideRail | IK | 14.32 to 12.28 | 24.15 to 22.38 | 13 to 9 |
| SideRail | FK | 14.62 to 13.00 | 27.07 to 22.33 | 12 to 10 |

Median hashing fell from 1.47–1.51 to 0.23–0.26 ms. The smoke fixture applied positive, negative and zero weights to 40 shape keys, then changed a weight and renamed and removed keys. Corresponding OBJ geometry records were identical for the original and indexed results at all three checkpoints. The scratch candidate demonstrates steady CPU savings, with tails still over budget. Identify the remaining scene/overlay stalls and verify normal Play pose freshness before closing the goal.

Approved production extraction: `src/scene/shape_keys.cpp` owns the lookup, `tests/test_animation.cpp` owns dense, sparse, duplicate, view-weight and edited-mesh parity, and the Hub owns `changelog.d/0657-ik-fk-frame-budget.md` and the paired timing report. Keep the instrumentation separate from the product path. This uses existing scene data and does not change public interfaces or persisted state.

Evidence: `D:/Blendity-agent-scratch/0657/shape-loop-attribution/summary.json`, `shape-loop-functional/report.json`, `shape-loop-probe/built.json`, and `C:/blab/0657-shape-loop.log`.

### Worker-count control and production handoff

The indexed scratch build completed two alternating SideRail repetitions at each of three worker settings. All 720 movements logged successful card presents and 57 spring chains. Automatic sizing missed 21 frame intervals across both gestures, eight workers missed eight, and 16 workers missed 14. With eight workers, the two IK runs averaged 10.66–10.77 ms and missed three intervals in total. The FK run still reached 21.57 ms. This experiment shows that the worker setting affects the measured workload, with intervals still over budget, and supports keeping the application-wide default while testing lower dispatch overhead during posing. Evidence is in `D:/Blendity-agent-scratch/0657/worker-attribution/summary.json` and `C:/blab/0657-worker-attribution.log`.

The approved production extraction in `src/scene/shape_keys.cpp` uses the measured per-list threshold and creates the indexes lazily to avoid empty-map allocations in the small path on MSVC. Two focused regressions in `tests/test_animation.cpp` pin weights, hash ordering, view controls and edit behavior. Independent source review approved source blob `34a33cf2` and test blob `4b9ae1cb`. Windows and WSL production app and test verification started from the verified object bank at `4f384b19`. Runtime qualification and publication are pending.

Before proposing a Play input-order change, verify against a fixed-step reference with the same handle and spring transforms. The current order intentionally excludes the extra solve in Play (ADR 0126). A candidate must advance physics once, share the correct pose across the main and detached windows, and keep the current edit Undo and Play Stop behavior.

### Next scratch optimization

The Scene overlay trace shows repeated outliers. `Editor::render_static_overlays` evaluates every eligible renderer before it knows whether it has any wire or loose-edge overlay to draw. For ordinary shaded meshes with a base with no loose edges and only active position-only modifiers, skip this overlay-only mesh evaluation. Leave wireframe, Display As modes, topological modifiers, and real loose edges on the original draw path. Use the existing `is_deform_only` contract and retain the current renderer output and selection behavior. Build this as a scratch toggle and compare alternating full-physics runs in the same package. Include loose edges, bounds and topology-modifier controls before considering production extraction. No approval for additional product code is assumed.

### Verification follow-up

Production Windows focused checks passed (19 of 19), followed by animation, assets, editor and physics (13,182 checks, zero failures) from the worktree with isolated scratch folders. Opening the same binaries from the scratch working directory initially hid relative fixtures. Linux animation and assets passed when their fixture files were available, and physics passed. The Linux editor rerun uses the worktree as its working directory so its manual and book fixtures are visible. The build and test hashes are in `D:/Blendity-agent-scratch/0657/production-win/built.json` and `production-linux.sha256`.

The overlay candidate is built and has identical Scene-view pixels with the shortcut enabled and disabled for a posed shaded rig, wireframe view and Array modifier. The initial full-window PNG mismatch was localized to the timing statistics text. The OBJ importer dropped the requested standalone loose edge, so that image does not serve as a loose-edge control. The candidate remains scratch-only pending real drag timings and a native loose-edge fixture.

Task 0658 separately addresses pose freshness. The fixed-clock Play probe confirmed a 31.913 mm worst hand discrepancy across 24 movements with springs. The owner approved task 0658 and ADR 0158. Implementation is in the separate worktree at `C:/blwt676`.

The corrected Linux editor run passed 4,118 checks. The Windows and Linux production groups are green at 13,182 and 13,090 checks respectively, including the round's tests. Linux's original 22 editor failures were missing manual and PDF paths from the scratch working directory, confirmed by the worktree rerun with isolated scratch output. The native loose-edge fixture also passed pixel parity with the overlay shortcut both ways, and a negative control without the loose edge produced different pixels. Evidence: `production-linux-editor-repo.log` and `overlay-native-wire/report.json`. The overlay A/B and candidate posing stress are queued in one isolated timing window.

The overlay shortcut reduced median overlay work on SideRail from 1.77–2.34 ms to 0.45–0.55 ms, and passed rendered parity. It did not improve the full gesture consistently. With automatic workers, mean SideRail IK work rose from 17.89 to 18.47 ms and FK from 19.54 to 20.40 ms. Both physics-enabled gestures remained over budget. Eight workers showed some average gains but still missed the budget. Keep this candidate in scratch and investigate the present stage separately. In this window the median SideRail presentation call often took 5–6 ms, compared with below 2 ms on several earlier paired runs. The trace cannot distinguish fence, image acquisition, copy and submission costs within that call. The next scratch measurements should make that distinction before changing the renderer.

Evidence: `D:/Blendity-agent-scratch/0657/overlay-loop-attribution/summary.json` and `overlay-loop-gpu.csv`. No geometry path, gizmo overlay, default worker setting or presentation behavior changed in the production 0657 extraction.

The production-linked Linux posing stress completed in 31.6 seconds in a clean timing window. The 50,000-vertex skin pose rows reported 0.85 ms Linear and 1.03 ms Dual Quaternion. The headless stress output records its own over-budget rows separately. The real window still determines acceptance of the active 60 fps goal. See `D:/Blendity-agent-scratch/0657/production-posing-stress/latest.md` and `C:/blab/0657-overlay-and-posing.log`. The blend-shape optimization is independently reviewable and the only implementation in this PR.
