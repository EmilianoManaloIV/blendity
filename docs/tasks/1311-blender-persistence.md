# 1311: Blender room save and offline reopen

- **Status:** in review
- **Authorization:** Owner-approved 1.2.6 task 097, Hub wiring.json persistblender.
- **Requirements:** R-01, R-06, Q-03 through Q-06 per 1284.
- **Decisions:** ADR 0123. Existing Blender save and load APIs.
- **Implementation:** Assigned integration worker with sequential test and review.
- **PR:** Hub integration pending.

## Goal
Prove that the recovered room survives a destination save and reopen without either sender.

## Scope
Opt-in extension of 1284. Exclude receiver changes, shared harness changes, rendering, live installs and editor launches by this worker.

## Likely files
tools/artist126/hub/room_blender/{run.py,probe.py,checks.py,test_persistence.py,README.md}, this spec and matching fragment.

## Acceptance criteria
1. Retain default run and offline verify behavior and every live gate. Refuse reused directories.
2. With --persist save room.blend after the final deletion and disconnect. After both senders and Blender exit, start a separate background Blender offline with scratch sources detached. Restore scratch paths even on failure.
3. Compare reopened mirror, object identities and hierarchy, mesh bindings and topology, UV layers, face assignments, shared material keys and packed map pixels with the validated final state. Reject extra helpers, a resurrected stair, missing baked stair or missing recovered texture.
4. Bind project and observations to the receipt and check process, run and build provenance. Reject missing, changed or replayed evidence and requests for persistence on default runs.

## Tests and checks to run
- Python unittest discovery in room_blender, stale evidence and failure controls, changelog check and diff check.
- No application or stress changes. Hub reserves native slots for actual run and verify.

## Risks and edge cases
Session UIDs are process-local. Compare persistent properties across processes. No credit for untransmitted UV2 or synthetic trials.

## Documentation to update
Runner README and changelog.d/1311-blender-persistence.md.

## Outcome
Twenty offline controls passed. Native qualification reserved for Hub.
