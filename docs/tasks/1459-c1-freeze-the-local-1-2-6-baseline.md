# 1459: Freeze the local 1.2.6 baseline

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task C1 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Freeze the local 1.2.6 baseline as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for C1 is the behavior below. No task dependencies. Compare the local Windows distribution with recorded SHA-256 pins and take example inputs from the approved Git tree.
- Exclude publication, deployment and unrelated changes.

## Likely files
- tools/verification/baseline127.py, tools/verification/baseline127.json and tests/test_baseline127.py. No registration needed.

## Acceptance criteria
1. Record source and executable hashes, scene fixtures and current results. Prove the fixture copies share no writable project paths with the originals.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Verify the artist room and three volume scenes against their generators. Compare copy hashes and filesystem identities across fresh scratch runs, mutate a copy, reject non-regular or hard-linked executables and linked paths including distribution and scratch ancestors before reading binaries or creating directories and missing or changed binaries. Record native checks separately under Hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1459-c1-freeze-the-local-1-2-6-baseline.md

## Outcome
Windows, 2026-12-28. Source commit 5e67f86246f737d9fb708239167724bc68fdae2d and Git tree 9fdc3c55cecc652736739e9a329e6565b766d78d. See tools/verification/baseline127.json for the two observed dist/windows executable SHA-256 values and 16 canonical Git blob content hashes (SHA-256). The binaries' exact build revision remains unverified.

- Run py -B tools/verification/baseline127.py DIST_WINDOWS with the local distribution directory. freeze creates a fresh directory under build with room, volumes and trash. Use a fresh invocation for each trial and set BLENDITY_PROJECT to the chosen copied project and BLENDITY_TRASH to that run's trash.
- py -B tests/test_baseline127.py -v passed 7/7. BaselineTests compared file identities, checked project-relative asset references, edited all 16 disposable files and verified unchanged originals and sibling copies. Hard links, missing scenes and stale or missing executables failed as expected.
- py -B tools/artist126/room/a126_room_fixture.py verify on the copied room passed. py -B examples/vg124/verify.py passed three scenes and examples() reproduced all three copies. py -B tools/dev/changelog.py check passed 471 fragments.
- No editor or geometry changes. Native execution and platform builds remain unverified under the Hub resource schedule.

Repair after independent testing. Reproduced both junction failures (5/7 passing). tools/verification/baseline127.py plain_path now checks ancestors from the filesystem root before check_inputs hashes executables, freeze creates scratch, or verify_copy reads copied files. The unchanged expanded suite passed 7/7 including rejection of matching executables under a junction and rejection before the redirected build folder exists. Real distribution recheck created build/baseline127-aiwdmp78/baseline.json. No native launch.

Review repair. check_inputs rejects non-regular or multiply linked executable files before digest. BaselineTests.test_shared_executable_is_rejected_before_hashing failed before the repair and now confirms zero digest calls. py -B tests/test_baseline127.py -v passed 8/8. The real distribution passed again in build/baseline127-uhdqe2f5/baseline.json.
