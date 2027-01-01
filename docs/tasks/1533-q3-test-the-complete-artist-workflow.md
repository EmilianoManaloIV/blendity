# 1533: Test the complete artist workflow

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task Q3 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Test the complete artist workflow as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for Q3 is the behavior below. Dependencies include H8, G8, U2, U3, U4, U5, U6, U7, U8.
- Exclude publication, deployment and unrelated changes.

## Likely files
- tools/verification/artist_flow127.py, tests/test_artist_flow127.cpp and tests/test_artist_flow127.py. The Hub owns test registration and joined builds.

## Acceptance criteria
1. Start in the Hub, recover or clone, edit and stage one component, reopen and verify the commit. Test offline, failed import and missing editor paths.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Run the dedicated p127_artist_flow127 group in an isolated directory. Use the Hub shell and startup dispatch, recover a loose scene offline, review a collider change and stage it through Git. Read HEAD and the index independently of the saved scene. Reopen both versions and check the lighting edit remains local. Reject stale import input and preserve settings on missing-version cancellation. Run editor under Hub coordination. No geometry changes or timed measurements.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1533-q3-test-the-complete-artist-workflow.md

## Outcome
The candidate is in tests/test_artist_flow127.cpp, run_artist_flow127_tests. It drives U1, U2 and U6 with mouse events, supplies the loose path via H8 dispatch_installed and checks a stale H7 import. It uses Editor::open_scene_for_test, scene_git_diff::compare, git_dependencies::review, git_partial::stage and project_git::execute. The expected HEAD is independently serialized from the original with just the collider changed. The recovered scene, source and pre-existing namesake are checked separately.

Run `py tools/verification/artist_flow127.py <joined-test-executable>` after registering the dedicated group. The parser accepted a complete synthetic transcript and rejected eight incomplete or invalid reports. All five action labels matched producer sources. Native runs await the Hub build slot and shared G7 hook. The Git steps use production APIs directly. Commit panel interaction and engine synchronization remain outside this test's evidence.

Independent test repair. The runner now requests p127_artist_flow127 as registered by joined tests/test_main.cpp and rejects failure rows or multiple summaries. Both retained tests in tests/test_artist_flow127.py passed. With the repaired runner preloaded, the Q5 artist launcher mock matched the joined table and all nine test_review127.py checks passed. These Python checks do not establish native execution.
