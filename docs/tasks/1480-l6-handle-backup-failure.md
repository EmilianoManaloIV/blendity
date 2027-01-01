# 1480: Handle backup failure

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task L6 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0221 and ADR 0223, no new decision
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Keep linked meshes unchanged when their backup fails and offer safe project-specific recovery choices.

## Scope
- In scope for L6 is the behavior below. Dependencies include L4, C3.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/core/history_failure.h and .cpp, tests/test_history_failure.cpp, this spec and matching fragment. Hub owns shared registration, scheduling, UI and native commits. Consume L4 LinkHistory::store and C3 Store::get("backup_failure") on a serialized worker per project.

## Acceptance criteria
1. Fail one backup in a 200-object batch. Default keeps that mesh and retries while 199 continue. Test prompt, skip, explicit overwrite and pause-all behavior.
2. Return warnings and retain failed work for the next worker tick. Ask waits for a choice bound to the exact pending update. Skip discards only that request. Explicit overwrite releases only that request once. Pause holds the entire batch and new arrivals until all backups succeed.
3. Reject missing or stale snapshots and invalidate old choices on supersession. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Exercise the acceptance case with an injected write failure and round-trip a real L4 backup in scratch. Verify choices, stale requests, policy changes and pause recovery. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1480-l6-handle-backup-failure.md

## Outcome
Implemented HistoryFailureQueue::enqueue, answer and tick against L4 LinkHistory::store and C3 Store::get. Six cases in tests/test_history_failure.cpp cover the criteria. py tools/dev/changelog.py check passed for 471 fragments. Hub registration, sync worker and prompt wiring, joined history_failure and editor runs on Windows and Linux, independent testing and review remain pending. No geometry or timing changes require stress measurements.