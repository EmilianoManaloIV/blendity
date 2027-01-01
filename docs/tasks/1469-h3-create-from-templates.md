# 1469: Create from templates

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task H3 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0184 and ADR 0223, existing project and settings boundaries
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Create a project from a Hub settings template with editable target platform and renderer. Keep starter scene generation in Editor::open_startup_scene.

## Scope
- In scope for H3 is the behavior below. Dependencies include C3.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/core/hub_templates.h and .cpp, tests/test_hub_templates.cpp and the matching fragment. Approved review repair 10 also covers src/editor/editor.cpp and tests/test_editor.cpp. Hub owns the New Project controls, launch, build and test registration. C3 owns project_settings.

## Acceptance criteria
1. Choose platform and rendering preferences. Cancel cleanly and reject nonempty destinations without overwriting them.
2. Preserve existing project data and unaffected behavior. Validate selections before creating files. Persist template, target_platform, renderer and template lighting and performance through C3. Reject a repeated create.
3. Apply the renderer to the first generated sample before saving it. Reopening a saved scene respects its own engine.

## Tests and checks to run
Exercise all presets, override persistence, cancellation, missing and empty directories, stale choices, unrelated data and repeat creation in scratch. Hub schedules hub_templates and editor groups on Windows and Linux. No geometry changes.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1469-h3-create-from-templates.md

## Outcome
Implemented hub_templates::defaults and create against project_files::create, save_artist_settings and C3 project_settings::Store. Studio, Game and Mobile are settings presets. The editor supplies the existing starter scene. Cancelling skips filesystem access. A settings I/O failure after manifest creation reports a partial project and leaves its contents intact.

Static verification on base 5e67f8624 passed for all three presets against C3 project_settings.cpp fields and H3 platform and renderer lists. py tools/dev/changelog.py check passed for 471 fragments. The joined candidate includes five test_hub_templates cases, including the existing-scenes regression. Review finding 10 adds renderer selection in Editor::open_startup_scene and an editor regression for both engines, first save and subsequent edits. Joined native verification remains pending.
