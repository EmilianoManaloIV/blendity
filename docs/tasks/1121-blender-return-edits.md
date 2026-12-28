# 1121 Blender return edits

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub brief 1121 on 439a18a3
- **Requirements:** R-05 and R-06 for native values and Blender interchange. Preserve R-10 filters and R-11 lighting. Q-03 through Q-06 for checks, bounded work and Undo.
- **Decisions:** 1069 return contract, ADR 0123, ADR 0134
- **Implementation:** assigned Blender adapter
- **PR:** Hub integration

## Goal
Let a negotiated peer request a proposal for a specifically authorized imported field after a Blender edit.

## Scope
Read managed local transforms, small fixed-topology vertex positions, simple light, camera and material settings. Leave legacy export, transport, authorization, durable receipts and source Undo to their owners.

## Likely files
- bridges/blender/blendity_livelink/snapshot.py
- tools/ll125/tests/1121/
- changelog.d/1121-blender-return-edits.md

## Acceptance criteria
1. Bind only explicit managed IDs and fields in the current session. Renaming preserves identity and duplication cannot redirect a write.
2. No reads of unsafe geometry during Edit Mode. Propose once after commit, acknowledge without echo and detect subsequent Undo.
3. Reject changed topology, stale scope and unsupported local data. Reconnect requires a fresh baseline.
4. Verify each supported field and axis conversion with isolated fixtures.

## Tests and checks to run
CPU Python fixtures then independent testing and review. Hub schedules Blender save/reopen, live conflict and Undo, responsiveness, editor and full platform suites.

## Risks and edge cases
Shared data, imported updates, stale references after Undo and unsupported shaders must never become implicit writes. Explicit polls only.

## Documentation to update
Add the round fragment and integration sample.

## Outcome
Seven CPU tests passed with py -3 -B tools/ll125/tests/1121/test_returns.py.
An in-memory receiver session dispatched a transform proposal once and accepted its acknowledgement.
Independent testing found an acknowledgement stall during Edit Mode. Review identified material ownership,
alpha, area scale and camera projection risks. Regression checks cover the corrections.
The receiver pauses for Edit Mode and reconnects for native history changes. It requires fresh binding after
imports and Undo. One-way transport and the transform-only source adapter limit live acceptance.
Hub owns joined revisions, runtime, CI and publication checks.
