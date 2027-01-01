# 1481: Restore or download a version

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task L7 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0221 for existing restore barriers
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Restore or download a version as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for L7 is the behavior below. Dependencies include L1, L4.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/core/history_restore.h and .cpp, tests/test_history_restore.cpp and the matching fragment. Hub owns shared registration and native integration.

## Acceptance criteria
1. Test pause for review, restore both, and engine-only until the next geometry edit. Validate downloaded files. A failed two-sided restore must preserve both previous states.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Use L4 binary snapshots and the C4 journal. Stage engine and optional source before any irreversible change. Exercise review, resume, geometry generation gating, second-stage failure, replay, stale and corrupt selections, verified export and destination collision in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1481-l7-restore-or-download-a-version.md

## Hub-approved native follow-up
U6 owns editor staging, sending, mode gates and source publication. L7 owns paired
receivers in Blender, Godot, Unity and Unreal. Negotiate history127 only with managed
geometry. Require a final canonical follow mesh in the current session. Return an
ll125_ack only after application and revision recording. Check stale, wrong-source
and failed frames for absence of success. Keep existing offers within 512 bytes.

## Interrupted restore repair
The Hub assigned L7 sender, receipt and four receiver changes against the joined trial.
For Both, preflight the canonical mesh without touching live geometry or advancing a
watermark. Keep a verified recovery copy until confirmed. Revalidate source and
followers before dispatching the final, publish the source in the same editor turn,
and distinguish lost confirmation from failed preparation. Check disconnect before
preparation and after native application. Retain the artist selection on interruption.

## Final refusal after preparation
The Hub assigned L7 the sender, four receivers and refusal regressions. A Both
request needs a preparation receipt advertising refusal support. A known failure
before native publication must consume the final revision and report rejection.
Restore the exact previous source only for the same transaction and unchanged
scene, managed route and mesh. Retain the selection for retry. Neither silence
nor an ambiguous post-write exception authorizes rollback.

## Outcome
Implemented HistoryRestore::apply and history_download in src/core/history_restore.cpp.
The two sides must stage privately before either noexcept swap. The host owns synchronization,
native decoding and persistence. Downloads use a verified same-directory hard link and fail
closed on filesystems without hard links. See tests/test_history_restore.cpp for four
scratch cases. The Hub must join L4 and C4, register history_restore and run the C++ suite
under its build allocation. Native receiver changes follow the U6 history_delivery.h
contract. The offline Blender managed geometry suite passed nine cases including
receipt and rejection paths. Joined builds and native verification remain outstanding.
