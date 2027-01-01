# 1468: Index recent projects

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task H2 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Index recent projects as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for H2 is the behavior below. Dependencies include C3.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/core/hub_projects.h, src/core/hub_projects.cpp and tests/test_hub_projects.cpp. Owner-approved review repair 3 and 7 also covers src/editor/project_home.cpp, src/editor/hub_projects_page.cpp and tests/test_hub_projects_page.cpp. Hub owns registration.

## Acceptance criteria
1. Find projects by path and identity. Verify pin, search, move, forget and missing-drive handling without deleting files.
2. Reuse Editor::load_bookmarks records and pins under the preferences directory. Keep unavailable rows searchable, order favorites before recents and never create project files.
3. Preserve the bookmark identity and pin on confirmed relocation. Refuse invalid destinations and conflicting identities. C3 Store has no project ID, so accept a trusted ID on first registration and otherwise use a local bookmark key. Never infer ownership from a name.
4. Require one identity owner before relocation. Exercise confirmed moves and cancellation in Projects, metadata-only Forget and path reuse through the editor. Preserve the headless guard.

## Tests and checks to run
Use test_hub_projects in scratch with legacy bookmarks, two projects, a renamed folder, corrupt records and a sentinel file. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1468-h2-index-recent-projects.md

## Outcome
Implemented the local index in src/core/hub_projects.cpp using project_files::remember_bookmark and the Editor::load_bookmarks naming rules. Tests in tests/test_hub_projects.cpp exercise list, find_path, find_identity, pin, relocate and forget. The C3 API in C:/blab/p127/returns/C3-api.md supplies settings only. A path-derived key is local to the bookmark unless a persistent identity is supplied.

At 5e67f8624 plus H2, py -B tools/dev/changelog.py check passed 471 fragments. Hub registration, native Windows and Linux groups and independent review remain pending. No geometry or timed runs apply.

Review repair 3 and 7 implements the unique owner check in hub_projects::relocate, Projects::confirm_location and Editor::remember_project / draw_bookmarks integration. Retain the independent duplicate-ID regression. Added shell and editor event tests in test_hub_projects_page.cpp and test_hub_projects.cpp. Native verification and independent re-review pending.
