# 1515: Unify repository state

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task G1 for local implementation and Hub approved G1–G8 session integration for U8
- **Requirements:** R-01, Q-03, Q-06
- **Decisions:** ADR 0169, ADR 0123
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Unify repository state as part of the approved 1.2.7 artist workflow.

## Scope
- Extract the status fields and file grouping from VersionControlState and accept_status. Associate each existing Git Status request with a single selection and operation. C3 has no repository-selection key. Keep selection local to the open project.
- Exclude publication, deployment and unrelated changes.

## Likely files
- G1 owns src/core/repository_state.{h,cpp}, src/core/project_git_status.{h,cpp} and tests/test_repository_state.cpp. G1 also owns src/editor/repository_session.* and returns/G1-wiring.patch. Hub owns editor adoption in version_control.h/.cpp and version_control_github.cpp and build/test registration.

## Acceptance criteria
1. Switch repositories in Setup, Project Git and GitHub. Verify path, remote, branch and status agree and stale results never appear.
2. Preserve existing project data and unaffected behavior.
3. Connect G2/G3 verified author, G4 staging, G5–G7 scene review and staging, and G8 push permission checks for U8. Use isolated scratch data only. No live credentials or remote operations.

## Tests and checks to run
In a scratch pair of directories exercise A to B to A, repeated refresh, failed and partial results, missing root, empty repository, hidden origin and staged/unstaged/conflict grouping. Run the editor group including run_repository_state_tests and existing Git tests under Hub coordination. Verify all three views after shared wiring. No geometry or timing changes.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1515-g1-unify-repository-state.md

## Outcome
RepositoryState::begin_status and accept_status bind each refresh to one selection. group_status reproduces the file lists from version_control.cpp. Tests in tests/test_repository_state.cpp cover delayed and failed replies and two scratch setups. The changelog check and dry-run fold passed. Hub registration, editor wiring and native checks remain pending per C:/blab/p127/HUB.md. See C:/blab/p127/returns/G1-api.md for consumers and integration.

Integration follow-up. RepositorySession::dispatch_git routes explicit file lists through G4. RepositorySession::profile verifies the selected G2 account through G3. The Hub patch joins these with U8 run_git, G5–G7 review and partial staging, and G8 confirmation. Added a scratch session stage/unstage test, an injected browser/profile test and fake push identities. The patch passed git apply --check and applied to isolated copies of the G3 core, U8 editor and base shared files. No native build or live operations were run. Hub still needs to apply the patch, register sources and tests, and verify the combined editor group and three panels. See C:/blab/p127/returns/G1.md.
