# 1385: Observe Blender volume metadata in disposable sessions

- **Status:** in review
- **Authorization:** Owner-approved 1.2.5 Hub dispatch for round 1385.
- **Requirements:** R-06, R-11 and Q-03 through Q-06.
- **Decisions:** ADR 0212 applies. No protocol changes.
- **Implementation:** Assigned Blender harness worker.
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555) via Hub.

## Goal
Collect native metadata and explicit camera preview evidence alongside the existing Blender baseline.

## Scope
Disposable Blender probe only. No bridge changes, gameplay claims, gate edits or native launches.

## Likely files
tools/ll125/volumes/probes/blive.py, tools/vg124/live/blender_probe.py,
tests/test_blender1385.py and the matching fragment.

## Acceptance criteria
1. Preserve ordinary baseline snapshots and markers. Opt in via the 1381 environment.
   Journal actual owner properties, transforms and local Mixed wall at all six ticks.
   Preserve profile links, enabled state and absence without inferring labels or physics.
2. Retain separate wire and hello records, omit VG1 on legacy, wait for EOF and
   fresh sync across the controls and wall reconnect. Publish session acknowledgements
   after capture. Reject incomplete sync, mismatched ticks and reused output.
3. Inspect an unmanaged manual box and actual wall parts through refresh, save
   to scratch and inspect the saved file offline with no connection or ack.
4. Record explicit trusted exposure preview, warnings and restoration from the
   bridge. Report unsupported actions, cells and missing data as gaps.

## Tests and checks to run
Focused Python CPU tests with disposable inputs, existing preview controls,
fragment check, independent test and review. Hub owns native verification and CI.

## Risks and edge cases
Partial frames, stale markers, missing owners and changed bindings must stay visible.
Legacy traffic and absent custom properties cannot prove callback silence.

## Documentation to update
changelog.d/1385-blender-volume.md and launch notes here.

## Outcome
### Launch requirements

Hub stages both probes through sandbox.py with its matching sender and bridges,
fresh isolated user and temporary directories, and a unique absolute case folder F.
Use Blender background factory startup with autoexec disabled, one thread,
Python exit code 1 and the staged blive.py. Keep VG_RUN and VG_FOLDER equal
to F, VG_CASE equal to its basename, and set VG_SUPPLEMENT=1. Keep the five
ordinary cases. Mixed and Freight retain their baseline records. Use the 1381
plan.json and barriers for controls, wall, legacy and effects. Leave F/blender
absent at launch. Wait for blender.closed before publishing a different port2.
After wall completion, run a fresh Blender process with the same F,
VG_CASE=offline and VG_OFFLINE=1. Keep its log separate. It loads the saved
wall after hash verification and writes tick 4 without a socket or ack.

Retain blender.wire and blender-2.wire, blender/*.hello, numbered raw JSON,
topic journals and wall.blend. Profile and collider observations come from
apply.Applier custom properties. AC2 X is reflected back to source millimetres.
Mixed checks local mesh position and dimensions only. Exposure uses the trusted
Hall v1 binding and volume_preview.preview. Gaps cover member labels, callbacks,
legacy actions and scope ownership. Baseline empty lists are compatibility fields
only. No supplemental silence or physics evidence follows from them.

### Verification

CPU only. Native sessions, offline Blender reopening and joined acceptance remain
with Hub.

Independent test engineer ran 13 CPU regressions in tests/test_blender1385.py
with simulated Blender and sockets, real Stream and preview code. The 11
tools/ll125/tests/1122/preview_test.py checks, bridges/blender/vg124_test.py
replay and tools/ll125/volumes/test_manifest.py staging test passed.

Review identified a missing inventory check. Sync now validates the distinct
owner count declared by src/editor/livelink.cpp at the start of each sync.
A framed short sync, duplicate owner, nested start and unmatched end all
failed before acknowledgement in the independent tests. Archived 470b wires
passed this inventory check for all five scenes (regression reference only).
