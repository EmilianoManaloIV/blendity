# 1518: Stage all or selected paths

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task G4 for local implementation
- **Requirements:** R-01, Q-03, Q-06
- **Decisions:** ADR 0169 (existing project Git worker)
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Stage all or selected paths as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for G4 is the behavior below. Dependencies include G1.
- Exclude publication, deployment and unrelated changes.

## Likely files
- Review repair also covers core/repository_state, editor/git_change_panel, editor/version_control.cpp and tests/test_git_change_panel.cpp.
- src/core/git_stage.h, src/core/git_stage.cpp, src/core/git_stage.inl and tests/test_git_stage.cpp. The Hub owns registration and editor wiring.

## Acceptance criteria
1. Stage and unstage project, folder and file selections. Respect ignored files and repository boundaries. Preserve unrelated staged work.
2. Preserve existing project data and unaffected behavior.
3. Hub-approved repair after independent testing. Before the first commit, unstage a selected addition even after further edits. Preserve the earlier index in a local Git recovery reference, the later working bytes on disk and sibling index entries. If preservation fails, leave the index unchanged.
4. Hub-approved review repairs 3 and 4. The editor must expose project, folder and file review on both sides of the index. Exclude tracked ignored files from counts and requests. Preserve stale selection refusal.

## Tests and checks to run
Use G1 root and snapshot with the existing Git worker. Expand only explicit project (.), folder (trailing slash) or literal file selections against current status. Exclude ignored and conflicting paths. Send a single checked file list to Stage or Unstage. Reject empty, missing or stale selections before writing.
Exercise new and committed scratch repositories, overlapping folders, ignored paths, deletion, unrelated index content, stale snapshots and unsafe paths. Run git_stage, project_git and editor under Hub coordination. No geometry changes.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1518-g4-stage-all-or-selected-paths.md

## Outcome
The joined candidate includes the initial-addition recovery hook and regression. Review repairs share eligibility between the worker and file picker and retain ignored paths with the accepted repository snapshot. See test_git_change_panel.cpp for editor checks. Native verification awaits Hub scheduling.
Implemented project_git::execute_stage in src/core/git_stage.cpp using project_git::execute, Status and the existing snapshot check in project_git.cpp::perform. Tests in tests/test_git_stage.cpp::run_git_stage_tests cover mixed selection, project staging, index preservation, ignored files and rejected requests. Account and scene-component operations remain separate.
The fragment passed py tools/dev/changelog.py check (471 fragments). Windows and Linux test execution and further review remain pending per C:/blab/p127/HUB.md. No publication requested.
Independent G4 failure at tests/test_git_stage.cpp (mixed unstage) traced to project_git.cpp::perform using rm --cached on an edited initial addition. git_stage.inl::unstage_initial prepares a locked index copy and verifies refs/blendity/unstaged/<tree> before replacement. The recovery tree persists locally until manually removed. The retained test now checks the saved blob and a simulated update-ref failure. Isolated py -B scratch Git 2.54.0.windows.1 command check returned A  Art2/item and ?? Art/item with earlier and later bytes intact. The candidate dispatches the helper in project_git.cpp::perform.
