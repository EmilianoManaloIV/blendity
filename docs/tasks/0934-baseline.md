# 0934: Auto Colliders performance baseline for 1.2.2

- **Status:** in review (approved for dispatch), earliest start 1, no producer dependency
- **Authorization:** Owner approved tasks 0932–0970 on 2026-12-21 via Hub dispatch. Worker implements and checks the harness only. Hub reserves native builds and measurements.
- **Requirements:** R-01, R-02, R-03, R-08 per ADR 0196 and Q-03, Q-04, Q-05 in docs/requirements.md
- **Decisions:** ADR 0196 (compound colliders), ADR 0056 (performance measurement), proposed measurement rules below. No new product ADR.
- **Implementation:** 0934 planning worker (cross-cutting driver and measurement protocol) for an isolated benchmark and evidence checks. Hub controls builds and timed runs.
- **PR:** none. Draft #550 at 2e7fbd1a1bdaf3dc6fedb045d6b3fabfd695d345 is the source inspected for planning.

## Goal

Give 0968 a replayable record of what 1.2.2 costs to preview, edit and simulate known colliders. Show the geometry and behaviour obtained for that cost so a failed fit cannot look like a speedup.

## Scope

- In scope are cold and repeated preview, single-part edit through apply, peak process memory, part counts and Jolt step duration. Include a serial 100-owner control for later batch comparisons.
- Exclude product changes, release retargeting, new presets, cache design, presentation latency, sustained stress and device claims. Leave 1.2.2 verification and targets intact. Quest is a cost preset until measured on hardware.
- Source basis is the revision above. docs/handoff/README.md, docs/perf/0880-index.md, docs/perf/0910-results.md and docs/tasks/0911-release.md distinguish development evidence from release acceptance. Obtain the Hub's accepted 1.2.2 commit and artifact record before timing. Never substitute the provisional 1.2.1 comparison or assume this planning checkout shipped.

## Likely files

Exclusive ownership per C:/blab/p123/tasks.csv row 0934 only.

- tools/ac123/bench.py orchestrates preflight, launches and summaries.
- tests/ac123/benchmarks/ contains an isolated native driver, frozen inputs, manifest schema, expected outputs and parser tests. Link the driver against clean release objects from the accepted sources in scratch, excluding entry points. Keep identical driver boundaries on both revisions. Record its hash separately from the shipped executable and verify flags and dependencies against the release build log. Label results as driver measurements.
- docs/tasks/0934-baseline.md and changelog.d/0934-baseline.md document protocol and evidence. Keep raw logs and binaries in Hub scratch. No edits to shared build files, existing tests or release trees.

## Acceptance criteria

1. **Freeze the run before sampling.** Save a dated, hashed manifest and compare observed values on every launch. Reject missing fields or drift before timing. Record the following.

   | Pin | Proposed value or required observation |
   | --- | --- |
   | Host | One Hub Windows 11 x64 host per docs/handoff/MACHINE.md. Record stable host alias, OS build, CPU model and logical count, RAM, GPU and driver, active power plan, worker counts and normal priority. Verify live values without tuning them. |
   | Build | Clean full Windows x64 Release with Jolt available. Pin source SHA, toolchain and SDK versions, compile/link flags, defines, Jolt revision, runtime library hashes, release and driver hashes, script version and command. Separate reduced Release with BLENDITY_NO_LIBS=1. |
   | Input | Seed 934 for every case, deterministic construction in fixed order, no jitter. Pin generator revision, model ID and SHA-256 of canonical ordered vertices, faces, transforms, components and settings. Record owner count, mesh sharing, budgets, padding, initial state, probes and timestep. |
   | Protocol | Pin timer and resolution, memory counter, phase boundaries, case order, reset policy, warmups, measured count and backend. Allow only declared revision and corresponding binary differences across paired runs. |

2. **Verify the workload independently of elapsed time.** Reuse the following controls from tests/test_physics.cpp:11–77, 79–109 and 3202–3219. Use identity transforms and zero padding unless specified.

   | Case | Required evidence |
   | --- | --- |
   | Connected door | Extrude the eight-point 0871 outline through z ±0.25. At limit 3 require three unsampled parts, both posts and header solid, (0,1,0) and (0.99,1.99,0) clear. At limit 2 require refusal with no mutation. Keep refusals outside successful distributions. |
   | Taper | Multiply upper cube vertex x by 0.6. At limit 32 require sampled coverage and 2–32 parts on 1.2.2. Preserve the actual count and diagnostic. |
   | Separate door | Use fit_door with two 0.5 × 2 × 0.5 posts and a 3 × 0.5 × 0.5 lintel. Require three parts at limit 3. Edit the first post height to 1.9, mark manual and apply. Verify retained local ID, manual flag and height after refit at padding 0.05. |
   | Repetition | Place 100 separate door owners sharing one mesh on a 10 × 10 grid at 5-unit x/z spacing, row-major. Serial preview must yield 300 parts. Apply outside preview timing, edit owner 50 (one-based) and verify all 99 other records unchanged. |
   | Play | Use the applied separate door without MeshRenderer and the two moving capsules below. Require passage and obstruction on every replay. |

3. **Measure defined intervals.** Use native monotonic wall time in ns and report ms. Keep fixture construction, validation, hashing and logging outside each interval. Retain errors and timeouts as failed rows.

   - Cold preview starts immediately before the first preview_compound request in a fresh process with the mesh loaded. Stop when the full result or refusal is available. Use one process per sample. OS file caches remain untouched. For 100 owners time the complete serial loop.
   - Warm preview repeats the same request in one process on unchanged owners with fresh output and no apply. Require equal cold and warm canonical part records, sampled state and diagnostics within the build. Normalize transient handles only. Record actual reuse if observable. Warm does not imply a cache hit. See src/scene/colliders.h, src/scene/colliders.cpp:359 onward and src/editor/world_kit.cpp:118–127.
   - Edit starts at the first change to an already prepared preview and ends on return from apply_compound, including manual marking and validation. Restore the same pre-edit state outside every interval. Verify saved parts via compound_parts. Check the refit result separately outside edit timing. This models src/editor/world_kit.cpp:176–204 and excludes input, redraw and Undo bookkeeping. Reserve visible response measurements for 0968.
   - Physics uses a fresh world per replay after start, gravity off, zero bounce, capsule radius 0.2, height 1.8, starts (0,1,-2) and (1.25,1,-2), velocity (0,0,4). Time each of 90 physics_world_step calls at dt 1/60 s, excluding world creation. Require final z > 1 and z within 0.09 of -0.45 respectively. Keep all step samples and report each replay's mean step cost and within-replay p95. The comparison statistic is p95 across replay means. Record pooled step p95 separately for spikes. Verify the same endpoints through Scene::update untimed. See src/scene/physics_jolt.cpp:270–296 and src/scene/scene.cpp:4039. Reduced builds must report Jolt unavailable, never the stub's zero cost.
   - Record Windows PeakWorkingSetSize in bytes at case completion in each isolated process, including setup and warmups, plus working set before the first operation. Report warm process peak once per series. Never infer per-call allocation from lifetime peaks. Compare only like process lifetimes. Log preview and active part counts by owner and total, with shape mix and manual count. Distinguish absent, refused and zero.

4. **Validate the series.** Follow C:/blab/p123/plan.md and docs/handoff/METHOD.md timed windows. Stage isolated runtime files and one runner for the Hub. Use timed-window.sh exclusively after verification releases the machine. Discard and repeat an entire tainted window. Run five excluded warmups followed by 30 measured iterations per case and configuration. Cold warmups also use disposable processes. Preserve order, every raw value, failures, window log and manifest hash. No trimming. Require 30 valid observations for a complete series. Report median (mean of sorted positions 15 and 16) and nearest-rank p95 (position 29) for 30 durations. Report memory and count ranges with sample counts.

5. **Make comparison reproducible.** Have 0968 replay the frozen reference alongside the joined candidate in the same quiet window. Calculate 100 × (candidate p95 / reference p95 − 1) only for matched successful cases with positive reference above timer resolution. Repeat increases over 10% in comparable cold or warm preview or physics in a second clean pair with reversed build order. Investigate repeated increases with raw traces, output differences and workload counts before disposition. Report edit deltas separately. Keep new quality modes and changed semantics in separate tables. No automatic change to 1.2.2 targets.

## Tests and checks to run

- Future protocol tests must reject a changed seed, mesh hash, host, flags, missing backend, taint, missing sample and duplicate index. Synthetic durations 1–30 must yield 15.5 and 29 after five discarded warmups. For 0968 comparison tests, verify a zero denominator produces an unavailable comparison and exactly 10% does not exceed the threshold.
- Run BLENDITY_TEST_FILTER="physics" and affected editor checks on Windows and Linux, full CI per ADR 0134. Run stress --only physics and --only editor separately from measurements. Require unchanged problem and overlap counts. Existing stress/stress_main.cpp:3875 and 6646 exercise other workloads and cannot supply these timings.
- Independent tester replays the controls and recomputes summaries from raw evidence. Independent reviewer checks timer boundaries, reset behaviour and source parity. Unit tests assert behaviour and statistics, never machine speed.

## Risks and edge cases

A stale preview, fallback triangle mesh or missing Jolt world invalidates a success. Check the 64-part ceiling and owner-local IDs per ADR 0196. Flag unresolved timer granularity, failed allocations and inconsistent outputs. Preserve invalid evidence and reasons. If a future asynchronous API returns early, wait for the matching completed result. Never compare queue submission with finished fitting.

## Documentation to update

Use the round fragment's PERFORMANCE and tools/README sections per ADR 0123. Document replay commands, units, evidence location and exclusions.

- Send 0968 the hashed manifest, frozen driver and fixture versions, raw rows keyed by build, backend, case, phase, iteration and step, summaries, checksums and clean-window logs. Record the handoff in the Hub dependency index.
- Share canonical model definitions with 0933. Add its building and route fixtures as separate matched runs when available without replacing the original controls. Coordinate any shared test registration with 0966.
- Send the Hub and 0970 the accepted reference identity, independent verdicts, missing coverage and investigation links through 0968. Keep unsupported paths explicitly unverified.

### Hub replay procedure

1. In isolated scratch, use the accepted revision's clean build.bat release console settings. Substitute the absolute path to tests/ac123/benchmarks/driver.cpp for %TEST_SRC% on the tests link line and add /I pointing to that revision's src directory. Use a separate object directory and executable, the same %LIBSRC%, %FLAGS%, %LINKFLAGS%, %CONSOLE_LINK% and Psapi.lib. Copy matching DLLs and shaders beside the driver. Repeat with the same driver source on the joined revision. Do not register this main in the unit or stress binaries. Use the same runner checkout for both.
2. Prepare one UTF-8 JSON CONFIG per executable. All values are strings. Supply absolute native paths driver, release (corresponding app executable) and build_log, the 40-character lowercase source revision in revision, configuration "Windows-x64-Release", backend "jolt" or "reduced", compiler, linker and sdk versions, flags (effective compile and link options including defines), jolt (linked version or "none"), workers (decimal JobSystem thread count), and window_script (exact unique Git Bash script argument for timed-window.sh). Confirm provenance against the build log and Hub acceptance record. The tool hashes binaries, logs and local runtime files but cannot attest compiler flags or owner acceptance from a binary.
3. From the runner checkout use py -3 -B tools/ac123/bench.py with each command below. Use unique paths outside the checkout. Run freeze CONFIG MANIFEST before the timed pair. It requests descriptions only. Record each manifest hash and inspect the input and build metadata. Keep the directory immutable during capture.
4. In a fail-fast Hub window script call run MANIFEST RAW for each build. Run under the helper in tools/dev/machine/timed-window.sh with a fresh log. Use summarize MANIFEST RAW LOG SUMMARY only after the helper drops its locks. Retain the script, window log, .hub.out, manifest, raw JSONL and summary JSON together. Verify their association in the Hub ledger. A failed capture needs fresh files and a new clean window.
5. Give 0968 both summaries and underlying records. Match protocol, plan, machine, models, Python, runner and driver source hashes, backend and build settings. Compare only equivalent geometry and behaviour. Treat model or output changes as needing review. Same-window pairs share a log hash.

Each case uses indices 0–4 for warmup and 5–34 for reporting. Cold launches each supply one row. Other series use one process each. Raw output lists owners in construction order separated by slashes and parts terminated by vertical bars. Each part includes ID, shape, manual flag, center, size, rotation, radius and height. The native driver enforces box shape, reports observed sampled state and preserves the preview diagnostic. Each replay reports its mean and p95 in milliseconds. The JSON series keys combine connected, taper, door or batch with /cold or /warm, plus door/edit, batch/edit and full-only door/physics. Each row includes ns or steps_ns, before_bytes and cumulative peak_bytes. Series include n, median_ms, p95_ms, resolution_ms, peak_bytes, parts and output_sha256. A constant part count is required within a series. Cold records the minimum process peak too. All times refer to the isolated driver.

## Outcome

Independent synthetic checks exposed lost partial rows on driver failure. Capture now emits available samples before rejecting the run. See tests/ac123/benchmarks/test_bench.py. Independent review requested observed coverage and diagnostic checks, complete GPU pins and per-replay means. These are now included. Pending Hub native verification, accepted SHA and measurements, paired comparison, CI and publication.
