# 1526: Connect Hub GitHub tools

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task U4 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Connect Hub GitHub tools as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for U4 is the behavior below. Dependencies include U1, G1, G2.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/editor/hub_github.h and .cpp, tests/test_hub_github.cpp, this spec and matching fragment, with shared registration coordinated by the hub.

## Acceptance criteria
1. Clone into a safe destination, select a branch and check status. A failed clone can be retried without overwriting another project.
2. Preserve existing project data and unaffected behavior. Reject nested project destinations, keep partial downloads intact and allow editing the destination before retry.
3. Use U1 github_page, G1 RepositoryState and G2 browser account controls. Run Git and network commands off the UI thread. Show the checked branch, changes and cached tracking counts. Only offer checkout on an unopened Hub clone, with clean status and reviewed tip. Route opening through Page::open.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1526-u4-connect-hub-github-tools.md

## Outcome
Local U4 candidate at 5e67f8624. src/editor/hub_github.cpp implements github_page, Panel::draw, clone, checkout and summary. U1 Page::open routes projects. G1 RepositoryState tickets bind status to the folder. G2 BrowserLogin opens the device page and project_github::execute validates the active account and clone destination. project_git::execute rechecks the snapshot and branch tip before switching.

Clang 21 -std=c++17 -fsyntax-only passed for implementation and tests with a temporary header overlay from U1, H1, G1 and G2. py tools/dev/changelog.py check passed for 471 fragments. tests/test_hub_github.cpp adds three cases in run_hub_github_tests. Pending hub registration, joined Windows and Linux editor tests, browser sign-in and live clone verification, independent testing and review. No geometry changes.

Review repair 4 covers navigation during clone and branch switch. Shell::write_project tracks the worker across pages. Page::open rejects requests for that checkout before dispatch, including manifest and scene paths. Retry resolves the current preferred editor. The paused worker and recording launcher regression in run_hub_github_tests awaits joined execution.
