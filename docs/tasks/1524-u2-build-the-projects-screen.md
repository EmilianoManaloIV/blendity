# 1524: Build the Projects screen

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task U2 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0184 (local project bookmarks)
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Build the Projects screen as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for U2 is the behavior below. Dependencies include U1, H2.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/editor/hub_projects.cpp and .h, tests/test_hub_projects_page.cpp, this spec and the round fragment. Hub owns U1/H2 linkage and runner registration.

## Acceptance criteria
1. Use thumbnails, search, favorites and recent projects. Test an empty list, missing drive, keyboard opening and cancellation.
2. Preserve existing project data and unaffected behavior.
3. Draw through U1 projects_page(), queue Page::open only on explicit selection, and use H2 for favorites and recency. Filter paths and bookmark identities locally. Keep unavailable entries visible but prevent launch.
4. Read the latest saved scene in Assets/Scenes with the bounded visual Git preview reader off the UI thread. Fall back to a folder when unavailable. Exercise the shell with scratch bookmarks, real keyboard and pointer events, and verify cancellation leaves the target unset.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1524-u2-build-the-projects-screen.md

## Outcome
Implemented in src/editor/hub_projects.cpp (projects_page, Projects::draw, thumbnail) against U1 Page and H2 list/pin. The four cases in tests/test_hub_projects_page.cpp use isolated preferences and U1 Shell::frame. py tools/dev/changelog.py check passed (471 fragments). Joined compilation and tests await Hub registration and a build slot. Windows object names must differ for H2 and U2 (build.bat lines 217 and 435). No geometry or stress changes.
