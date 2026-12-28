# 1122: Blender volume integration

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub 1122 on 439a18a3
- **Requirements:** R-05/R-10 camera look, R-06 saved metadata, R-11 preserve GI, Q-03 tests, Q-04/Q-06 on-demand work, Q-05 reversible preview
- **Decisions:** ADR 0203, 0208, 0209 and 1070 binding contract
- **Implementation:** assigned Blender worker
- **PR:** Hub stack

## Goal
Inspect saved group boundaries and try a trusted camera exposure without running gameplay.

## Scope
- In: VG1 and AC2 custom properties, explicit Blender Python preview of a selected group, diagnostics and restoration.
- Out: new wire messages, physics, automatic camera tracking, baking and renderer parity.

## Likely files
- bridges/blender/blendity_livelink/{vg124,volume_preview}.py
- tools/ll125/tests/1122/

## Acceptance criteria
1. Reopen a complete multi-owner snapshot offline and inspect transformed enabled boundaries. Preserve AC2 and unrelated data.
2. A selected camera group previews weighted post_processing exposure only with one exact enabled local binding. Missing, ambiguous, unsupported, disabled or changed inputs remain inert and explain why. Restore on normal exit and error, preserving later local edits.
3. Removing an owner or changing collider source during transfer prevents stale preview. A fresh complete sequence recovers. No gameplay dispatch, generated physics or persistent preview objects.

## Tests and checks to run
- CPU fixtures for successful, interrupted, rejected, restored and serialized snapshots. Blender background save and fresh reopen in Hub sandbox.
- Hub joined Live Link/editor checks and responsiveness stress. No geometry kernel changes.

## Risks and edge cases
Native analytic X reflection differs from AC2 glTF. Reject incomplete offline copies and stale trigger references. Preview is a point-in-time inspection, never a live callback.

## Documentation to update
- changelog.d/1122-blender-volume-integration.md

## Outcome
On 439a18a3 plus the 1122 diff, py -B tools/ll125/tests/1122/preview_test.py passed eleven CPU cases after fixes for fractional owner IDs, a boolean version in one saved copy and recursive deletion across overlapping groups. Legacy py -B bridges/blender/vg124_test.py and py -B bridges/blender/ac123_test.py passed. See Receiver._drop and fingerprint in vg124.py and inspect_group and preview in volume_preview.py. Group preview is explicit, uses enclosing boxes for non-box shapes and applies exposure only. Resync older metadata for a completeness fingerprint.

Hub to run preview_test.py save and reopen modes in separate Blender processes, verify the POST_VIEW overlay, check the joined 1115/1116/1120 capture and 1070/1081 residency paths, and record editor, performance and CI evidence. No Blender or GPU slot used here. Independent review and candidate identity go in C:/blab/p125/returns/1122.md.
