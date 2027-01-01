# 1534: Run all four native regressions

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task Q4 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Run all four native regressions as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for Q4 is the behavior below. Dependencies include A5, A6, A7, A8, Q2, Q1.
- Exclude publication, deployment and unrelated changes.

## Likely files
- tools/verification/native127_runtimes.ps1, tools/verification/native127.py and tests/test_native127.py. Hub joins A5-A8, C5, Q1 and Q2.

## Acceptance criteria
1. Repeat the room and reference tests with real applications on copies. Compare counts, time, memory and disk use to baseline. Record each unsupported capability or missing runtime explicitly.
2. Preserve existing project data and unaffected behavior. Use fresh scratch roots and verified C5 room copies. Never infer a native pass from discovery or a missing producer.
3. Inventory Windows runtime paths and product versions without launching. Keep multiple versions distinct. Associate Q1 budget comparisons with the exact runtime and report incomplete or failed evidence separately.

## Tests and checks to run
Run `py -B tests/test_native127.py` in the joined tree. Exercise version selection, copied fixtures, failed launch, missing automation and Q1 comparison with offline data. Check discovery and staging separately. Reserve all native, build and timed work with the Hub.

- `py -B tools/verification/native127.py inventory` reads Windows executable metadata. Use an exact returned version including its build suffix. The search covers Unity Hub, Epic Games and Blender Foundation under Program Files and portable Godot under Downloads/Software Installations. Missing means absent from this search.
- `trial ENGINE VERSION room NEW_DIRECTORY --sender EXE` plans the existing 1.2.6 room persistence regression and offline verification. Use a short external scratch root. Unreal also stages and builds LobbyEditor. The older room remains separate from the C5 workload.
- `trial unity VERSION connected NEW_DIRECTORY --sender PAIRED_EXE --tests TESTS_EXE` delegates the edited C5 run to Q2. Set ROOM126_SLOT_END with a UTC offset per pairbase._remaining.
- `trial ENGINE VERSION qualify NEW_DIRECTORY` selects A5 through A8. Unity also requires `--house SOURCE_COPY` for a matching Unity release. Unreal builds a fresh ll125 Lobby and checks the automation report for the joined cases. Godot uses the matching console and Blender uses factory startup.
- Append `--execute` to one trial only in its reserved window under Hub supervision. Check the numbered logs, completed.json and each producer's receipts. Each attempt needs a new root. A completed command does not establish reference transport or a timing result.
- `compare ENGINE VERSION PLAN RUNS CAPABILITIES` reads Q1 JSON inputs for the C5 room with context.engine equal to lowercase engine, a space and the exact inventory version. Supply observed C6 capability keys mapped to booleans for that session. Absent keys remain unverified. Q1 rejects incomplete pairs and reports changes in startup, edit, transfer, idle memory, cache growth and active asset counts. Keep the original native observations with each report.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1534-q4-run-all-four-native-regressions.md

## Outcome
Seven offline tests passed with Q1 and C5 on the Python import path. A scratch Unreal project staged with the copied 98,531-byte replay stream. Discovery found two Unity builds and one installation each of Unreal, Godot and Blender. Exact paths and versions are in the Hub return Q4-runtimes.json.

Native room and receiver results, end-to-end reverse reference transport, live capability observations and measured baseline comparisons remain unverified. The Hub must join A5 through A8, C5, Q1 and Q2, supply the paired sender and reserved runs, and collect Q1 observations with pre-agreed limits. No build or application launch was authorized for this implementation step.
