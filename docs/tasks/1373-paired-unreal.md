# 1373: Gate paired Unreal sender on editor readiness

- **Status:** in review
- **Authorization:** Hub round 1373 under approved 1.2.6 tasks 033–040 and 097
- **Requirements:** R-01, R-06, Q-03 through Q-06 (1335)
- **Decisions:** Existing ADR 0055 and 0086 guards retained. No new product decision.
- **Implementation:** ue1373 integration task with sequential independent testing and review
- **PR:** pending Hub integration

## Goal
Avoid spending the sender frame budget during UE startup. The pairue2 diagnostic recorded the
sender screenshot before plugin loading and found empty editor-created directories after timeout.

## Scope
Disposable 1335 tooling only. No receiver or sender product changes, builds, live runs or deployment.

## Likely files
- tools/artist126/hub/paired/unreal/{Pair1335.inl,pairunreal.py,README.md}
- tools/artist126/hub/paired/sender/pairbase.py (optional peer check during startup)
- tests/artist126/pairunreal/test_pairunreal.py and tests/artist126/pairbase/test_sender.py

## Acceptance criteria
1. Only a fresh authorized editor tick with GIsRunning and EditorReady starts pairing.
   Delayed startup consumes no sender frames. Publish the port only after validated sender scope.
2. Bound waits by the slot and phase timeouts. Fail promptly on editor loss before pairing or
   sender loss during live capture. Require live success, clean sender receipt and separate cold replay.
3. Keep prelaunch Content entirely empty. Only during verification tolerate empty Collections
   and Developers/<local user>/Collections directories and their parents. Reject files, links,
   unexpected directories, stale handshakes, modified inputs and wrong approvals.
4. Preserve native assertions and evidence checks. Document fresh staging and remaining native checks.

## Tests and checks to run
Python offline pairunreal and sender controls, diff and fragment checks. No geometry or product
stress applies to disposable orchestration. Hub schedules native verification separately.

## Risks and edge cases
Avoid partial handshake reads, stale tokens, repeated launches and orphaned children on failure.
A successful synthetic run cannot establish real timing or receiver behavior.

## Documentation to update
Update the paired Unreal procedure and changelog.d/1373-paired-unreal.md. No user-facing change.

## Outcome
Offline Windows controls passed (15 paired Unreal, 18 sender). Independent test-engineer
covered a simulated 200-second delay, peer loss, stale handshake, slot expiry, folder policy
and linked content. The probe publishes readiness by rename after the tester flagged a possible
partial read. Fragment and diff checks passed. Independent review receipt and final revision
belong in the Hub handoff (returns/ue1373.md). Native build, live recovery and cold replay
remain pending a fresh Hub stage. No CI or publication in this assignment.
