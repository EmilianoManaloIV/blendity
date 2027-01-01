# 1531: Capture baseline and limits

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task Q1 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Compare isolated 1.2.6 and candidate room captures under conditions agreed before the Hub grants a timed slot.

## Scope
- In scope for Q1 is the behavior below. Dependencies include C1, C5.
- Exclude publication, deployment and unrelated changes.

## Likely files
- Q1 owns tools/verification/budgets127*.py, tests/test_budgets127*.py, this spec and the matching fragment. C1 and C5 supply read-only pins. Hub follow-up authorizes the measurement driver. The Hub and engine leads own native hooks.

## Acceptance criteria
1. Record startup time, idle memory, repeated mesh update time, transfer bytes, cache growth and asset counts on fixed hardware. Agree comparison conditions before testing.
2. Preserve existing project data and unaffected behavior.

## Blender logical recovery growth

Hub follow-up authorizes the logical size of the embedded Blender catalog. Both pins use
the exact UTF-8 length of the collection index verified by wall_frame.embedded_recovery.
This excludes geometry storage, memory and disk size. Keep disk_cache_bytes null. Record
the same run, initial and final stages, increasing revisions, index SHA-256, pin and geometry
counts. The raw comparison must reject missing, mismatched or mixed observations and
recompute signed growth with the unchanged 64 MiB ceiling. Other engines retain disk
measurements. Keep reservation and isolated profile checks in force.

## Capture protocol

From the root run `py -B tools/verification/budgets127.py PLAN.json RUNS.json [--baseline-only]`.
Save stdout separately. Exit 0 means complete within ceilings, 1 reports excesses and 2 rejects invalid evidence.
Keep one plan per engine, executable flavor and machine. Agree it with the Hub before any timed launch.
Use five independent fresh launches per side, fresh process and empty isolated project caches each time,
same power profile and no competing jobs. Direct-open the C5 room after room127.verify on a new copy.
Pin the corresponding C1 baseline127.json executable and hash the actual candidate binary.
Compare the same engine version, bridge settings, renderer and camera. Record the bridge hash per side.

- Plan JSON contains agreement (Hub receipt ID), context, builds and limits. Context includes hardware
  (machine, CPU, GPU and RAM), os, driver, engine (including version), settings, executable,
  room_sha256 (C5 room.scene), cache ("cold") and workload ("wall-1"). Use strings.
  Builds maps baseline and candidate to editor_sha256 and bridge_sha256. Baseline-only needs just baseline.
  Limits are nonnegative integer ceilings for startup_ms, idle_bytes, update_ms, transfer_bytes,
  cache_growth_bytes, meshes, materials and textures. Apply to every observation, including both inventories.
- RUNS is an array. Each trial repeats context and agreement, with side, build (matching builds entry),
  pair (1..5), unique run_id, launch_ns, ready_ns, idle_ns, idle_bytes, before, after and updates.
  Use one monotonic nanosecond clock. Mark launch immediately before starting Blendity and ready at
  first interactive room frame. Sample editor working set 10 to 11 seconds later with the room idle.
  After initial sync settles and again after the final edit settles, record cache_bytes (logical size of
  the same dedicated recovery cache) and active engine asset counts meshes, materials and textures.
  For disk measurements use budgets127.inventory(cache, meshes=..., materials=..., textures=...) on the settled scratch directory.
  Use the current working set from tools/soak_122.py memory(child), excluding the peak.
  Count distinct active assets, excluding backups. Retain raw evidence with each run ID.
- Make ten serial edits to mesh 0 on Wall 1. Alternate moving the first vertex +1 cm on X and restoring it.
  For each edit use tools.ll125.metrics.capture.Capture.mark for input and first verified visible frame,
  and sent for each transmitted chunk including retries. Append its data (input_ns, visible_ns, streams
  including geometry, image and lightmap). Transfer bytes sum all streams across the ten edits.
  Report signed cache growth, all update durations, median, nearest-rank p95, maximum and candidate deltas.
  Missing telemetry leaves the run unverified. Synthetic tests never qualify as native evidence.

## Measurement driver follow-up

The Q5 gap requires actual process launch, idle RSS, before and after inventory, ten serialized
wall edits with verified presentation and wire observations, and alternating fresh pairs.
Exercise dispatch and failure behavior offline only. Never qualify missing native observations.
Diagnostic ceilings per launch are 15 s to room, 2 GiB idle, 2 s per edit, 16 MiB transferred,
64 MiB net recovery growth, 10 meshes, 3 materials and 3 textures. These are review triggers
for both builds. Mesh ceiling allows one per C5 placement, material and
texture ceilings follow C5 fixture counts including the environment. Time and byte limits are
proposed tolerances for the small room, without prior performance evidence.

Hub accepted these diagnostic ceilings before capture. Use a Hub-reserved isolated desktop.
Run `py -B tools/verification/budgets127_driver.py PLAN NEW_DIR BASELINE_EXE CANDIDATE_EXE --adapter MODULE --hub-slot RECEIPT`.
Set context.engine to the lowercase engine and exact Q4 version separated by a space.
The driver discovers the runtime, creates fresh C5 projects and alternates five pairs.
Keep plan.json, reservation.json, each trial.json and editor.log, runs.json and report.json.
A slot ID attests a reservation. The Hub supervisor enforces exclusivity and deadlines.

The adapter module supplies session(root, side, runtime, run_id, env) as a context manager
for an isolated receiver. Keep all evidence under root, redirect the actual recovery cache to
root/recovery and close the receiver on exit. Require synthetic=False, context() matching
measured conditions, bridge_sha256() from the loaded bridge and ready(pid) returning the
interactive room timestamp on the monotonic_ns clock. After RSS sampling, pair() connects
the scratch session. settled_assets() waits for quiescence then returns lists of stable string IDs
for meshes, materials and textures. close_editor(pid) closes only the scratch editor normally.

Use driver sender_preferences in fresh scratch preferences. The Ctrl+Alt+Shift shortcuts F1
and F2 enable identity and start Live Link. Use the normal pairing UI on the isolated desktop.
F3, F4 and F5 with the same modifiers select Wall 1, enter vertex mode and select vertex 0.
Confirm Scene focus and PID for each input. In set_vertex(token, 10, 0, 0, target), use
move_keys(target) with a frame per key. Return token, verified=True, increasing presentation
frame, visible_x in sender coordinates, input_ns and visible_ns, wire_complete=True and
chunks with stream and bytes per transmission. Include previews and retries. Require independent
verification of displayed revision and geometry. Fail closed if any required telemetry is missing.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1531-q1-capture-baseline-and-limits.md

## Outcome
Windows offline checks passed on 2026-12-28. Run py -B -m unittest discover -s tests -p test_budgets127.py -v
for seven tests including scratch cache size, CLI input preservation, counter validation and limit failures.
py -B tools/dev/changelog.py check passed 471 fragments. Compared BASELINE to C1 baseline127.json
executables and ROOM to SHA-256 of C5 room127.fixture()["room.scene"]. Both matched.
Hub follow-up added budgets127_driver.py. Offline unittest discovery with test_budgets127*.py
passed 15 checks including six driver tests with process, events and clock isolated. The Blender follow-up adds offline coverage in test_budgets127.py,
test_budgets127_driver.py, test_native127_blender.py and test_review127.py. Both pins must
supply the embedded index metric with verified observations before and after ten edits.
Stock keyboard verification, actual timed captures and independent review remain open.
