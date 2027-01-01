# 1539: Integrate the local 1.2.7 changes

- **Status:** in review
- **Authorization:** Owner approved all 80 local 1.2.7 tasks and their integration
- **Requirements:** Q-03, R-01
- **Decisions:** ADR 0223
- **Implementation:** Hub
- **PR:** deferred by owner

## Goal
Connect the approved 1.2.7 features in both local Windows editions.

## Scope
- Join project settings, Hub routing, scene persistence, Live Link, artist controls and tests.
- Exclude publication and owner project edits.

## Likely files
- src/editor/editor.cpp, livelink.cpp and headers, artist126 settings, src/scene/scene_io.cpp, tests/test_main.cpp

## Acceptance criteria
1. Changing legacy settings preserves new project fields. Local settings use their separate file.
2. Follow, freeze and unlink resolve against the current placement scope.
3. Each new test group runs in the assembled editor test suite.

## Tests and checks to run
Run focused settings and link tests, then Q2 through Q8 on the integrated candidate.

## Risks and edge cases
Reject stale writes. Do not infer shared identity from display names or erase unknown records.

## Documentation to update
changelog.d/1539-integrate-127.md

## Outcome
Joined the Hub, project settings, editor, Live Link and four bridges. The Windows integration run passed 10,217 checks after shortening the recovery directory. A subsequent Unity connected-room trial verified one shared wall mesh, both doorways, stable material bindings, UVs and six fitted wall colliders across an edit. The paired sender overlay is restricted to verification builds. Earlier experimental nested recovery caches are left untouched. No released version used that layout. The final replay regression, interactive timing, package and installation checks are separate acceptance steps.
