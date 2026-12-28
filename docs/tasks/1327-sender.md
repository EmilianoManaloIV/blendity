# 1327: Paired inventory frame regression

- **Status:** in review
- **Authorization:** Owner-approved 1.2.6 plan, Hub sender1327 assignment following 1315
- **Requirements:** 033–040 paired recovery
- **Decisions:** ADRs 0211, 0212, 0215
- **Implementation:** Hub integration implementer with independent testing and review
- **PR:** Pending Hub integration

## Goal
Reproduce the 55 Win7 failures and verify complete paired inventory frames with precise owner and revision values.

## Scope
Sender and reconcile inventory contracts only. Preserve pairing, snapshot and journal guards. No engine or shared build changes.

## Likely files
- tests/artist126/syncsender/a126_syncsender_test.cpp
- tests/artist126/reconcile/a126_reconcile_test.cpp and src/editor/artist126/syncsender/a126_syncsender.h if needed

## Acceptance criteria
1. Parse complete production frames for every policy, preserving scope, mode, ordering, catalog version, retention and exact decimal revisions above 2^53.
2. Verify the largest supported owner and reject the whole inventory for unsafe or zero IDs. Keep invalid revision and empty inventory coverage.
3. Reproduce on 32c358e46 and pass both focused groups with independent verification.

## Tests and checks to run
Windows focused C++ runner, fragment validation and diff checks. Hub owns joined Windows/Linux and editor runs. No geometry or performance changes requiring stress.

## Risks and edge cases
A rejected inventory produces no JSON. Distinguish the cross-frame numeric owner limit from string revisions. Avoid accepting partial inventories.

## Documentation to update
changelog.d/1327-sender.md and Hub return with rerun commands.

## Outcome
The baseline rejected the fixture before serialization. Each of five policies then failed eleven checks on empty input. Local scene IDs are uint64_t, allocated from 1 (src/scene/scene.cpp, Scene::create). Paired IDs must be 1 through 2^53−1 because numeric object frames also carry them (Snapshot::accept, Provider::record and Peer::inventory). Unity SyncScope.Owner, Godot project_sync.gd and Unreal BlendityProjectWire.h enforce that limit. Blender sync126.py accepts wider decimal inventory strings. Revisions are independent decimal strings.

Windows focused baseline reproduced 55 failures in 377 sender checks and zero in 78 reconcile checks. Independent test run passed 404 sender and 78 reconcile checks (build/1327/base.log and test.log). Independent reviewer approved tree 5be121141a766d1616a8f1b3f405b22d2cc095dd with no findings. Hub owns joined builds and publication.
