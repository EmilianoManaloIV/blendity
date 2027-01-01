# 1522: Complete commit and push flow

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task G8 for local implementation
- **Requirements:** Q-03, R-01, Q-06
- **Decisions:** ADR 0169 (existing Git service and separate Live Link review)
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Complete commit and push flow as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for G8 is the behavior below. Dependencies include G3, G7.
- Exclude publication, deployment and unrelated changes.

## Likely files
| Owner | Files | Responsibility |
|---|---|---|
| G8 | src/editor/git_workflow.h and .cpp, tests/test_git_workflow.cpp, this spec and fragment | Review controls and worker checks |
| Hub | version_control.cpp/.h, build and test registration | Connect U8, G3 and the existing worker and confirmation UI |

No overlap with G7, which writes the index. Read its staged versions through existing status and commit requests. Keep branch operations on the existing paused Live Link path.

## Acceptance criteria
1. Review staged contents and author, commit locally and optionally push. Test failed push, retry, account change, branch switch and the existing Live Link pause and review.
2. Preserve existing project data and unaffected behavior. Keep scoped exclusions, merge completion and reviewed working-file fallback.
3. Show the effective author, branch and staged paths before confirmation. Commit locally without network access. Push separately with confirmed origin, branch, tip and checked account. A failed push keeps the commit, and retry requires fresh confirmation.
4. Exercise scratch Git, account and branch changes, and existing Live Link pause/review tests under Hub scheduling. Record any pending joined checks explicitly.
5. Hub repair for Git review finding 5. Refuse component staging at confirmation while the active scene is dirty, pending edits, playing or awaiting review. Leave collaboration and the index untouched. Preserve whole-file staging and allow the reviewed component after reopening the saved scene.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1522-g8-complete-commit-and-push-flow.md

## Outcome
Implemented in git_workflow.cpp using VersionControlState::pending and project_git::Request. draw_commit preserves index versions, exclusions and full merge completion. draw_push prepares a new confirmation after failure. confirmation_error checks current repository, account and author. record_result keeps commit warnings and retry details.

Static checks on base 5e67f8624 plus G8: py tools/dev/changelog.py check passed (471 fragments). U8 version_control.cpp calls the controls, confirmation check and result handler and retains the branch_ticket_ checkout guard. G3 resolve_author feeds the display through shared wiring owned by the Hub.

The 1522 regression in tests/test_version_control.cpp drives component confirmation after an unsaved edit, compares scratch index and scene bytes, then reopens the saved scene and confirms staging. Native checks pending the Hub slot and registration. Run run_git_workflow_tests (1522) with scratch project/trash and run_version_control_tests including the 1269 paused switch and moved merge target cases on Windows and Linux. The 1522 scratch runner restricts transport to file and redirects push to a temporary bare repository. Verify G3/G7 and U8 together before acceptance.
