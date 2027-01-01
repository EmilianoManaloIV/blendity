# 1462: Define change and recovery records

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task C4 for local implementation
- **Requirements:** Q-03
- **Decisions:** Follow ADRs 0221 and 0230 for ordered confirmation and separate recovery metadata.
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Define change and recovery records as part of the approved 1.2.7 artist workflow.

## Scope
- Provide a C++17 in-memory journal per trusted stream for H6, L1, L4, R4 and I6. Callers own identity construction, durable storage, payload checks and native transactions. Leave existing Live Link protocols unchanged.
- Exclude publication, deployment and unrelated changes.

## Likely files
- C4 owns src/core/revision_journal.h and tests/test_revision_journal.cpp, this spec and its fragment. Hub owns shared registration.

## Acceptance criteria
1. Replay the same revision twice and an older revision late. Neither can replace a newer confirmed result.
2. Reject wrong streams, missing identifiers, revision zero and conflicting content at the same revision before calling native code.
3. Only successful transactions advance the confirmed record. Keep its predecessor as recovery metadata. Failed and recursive attempts leave both unchanged. Recover a trusted checkpoint once into an empty journal without running native work.
4. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Run revision_journal and editor in scratch under Hub coordination. Check callback counts and exact current and previous records through replay, failure, reconnect and uint64 exhaustion. No geometry or timing changes.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1462-c4-define-change-and-recovery-records.md

## Outcome
Implemented RevisionJournal::apply, load and record in src/core/revision_journal.h. Four cases in tests/test_revision_journal.cpp exercise replay, rejection, rollback and recovery. Hub registration and Windows/Linux execution remain pending under the shared build schedule.
