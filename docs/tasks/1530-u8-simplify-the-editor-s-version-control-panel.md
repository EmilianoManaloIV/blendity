# 1530: Simplify the editor’s version control panel

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task U8 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Simplify the editor’s version control panel as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for U8 is the behavior below. Dependencies include U1, G6, G3.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/editor/version_control.cpp, src/editor/git_change_panel.{h,cpp}, tests/test_git_change_panel.cpp and matching fragment. Hub owns state header and registrations.

## Acceptance criteria
1. Show branch, author, push account and changes together. Test tree selection, partial state, dependency preview, accessible controls and clear recovery after failure.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Check folder and project selection including mixed state, scene component dependency reasons and explicit inclusion, invalidation on refresh, labeled keyboard controls and worker failure recovery. Use the editor group in scratch under Hub scheduling. No geometry stress applies. Follow ADR 0180 for worker access and shared setup.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1530-u8-simplify-the-editor-s-version-control-panel.md

## Outcome
Local candidate on 5e67f8624. Editor::draw_version_control_git shows the repository summary and routes G8 review. run_git applies G1 status tickets, uses G3 push checks and sends only reviewed components to G7. git_change_panel::Panel groups project paths and G5 rows, and review_components requests G6 reasons. The G1 shared patch supplies profile updates and G4 dispatch.

tests/test_git_change_panel.cpp adds three tests covering the summary, mixed selection, keyboard stops, staging failure recovery and the parent dependency of a collider edit. Native verification awaits Hub registration and a scratch editor run on both platforms. The editor and test contexts of G1-wiring.patch pass git apply --check in U8 and the core contexts pass against G3. The isolated base lacks G3 Request fields. git diff --check and py tools/dev/changelog.py check and fold --dry-run passed. No geometry stress applies. Hub to check the existing success fixture in tests/test_version_control.cpp against G8 confirmation prerequisites.
