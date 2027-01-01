# 1461: Define saved project settings

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task C3 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0223 (scoped artist settings), ADR 0182 (project recovery)
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Define saved project settings as part of the approved 1.2.7 artist workflow.

## Scope
- Extend Blendity.settings using ADR 0223 framing and project_files guarded writes. Resolve project creation, version, history, import, reference and image defaults. Expose a filtered legacy view for the existing editor store. Keep unknown records opaque. Per Hub request, include L3 object instance_mode in the editor view and test follow, frozen and unlinked choices.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/core/project_settings.h and .cpp, tests/test_project_settings.cpp and the fragment below. Hub owns registration and editor wiring.

## Acceptance criteria
1. Round-trip new and legacy settings. An older project opens with safe defaults and unknown settings survive.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Check missing settings, explicit defaults, actual 1.2.6 records, forward fields through legacy edits, malformed records and stale writers. Run project_settings, a126_settings and editor under Hub coordination. No geometry stress applies.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1461-c3-define-saved-project-settings.md

## Outcome
Implemented project_settings::Store in src/core/project_settings.cpp. Store::load validates before replacing state. Store::legacy_payload and replace_legacy separate legacy and L3 fields from newer and unknown records. Store::read/write reuse project_files::read_artist_settings and save_artist_settings. Four tests in tests/test_project_settings.cpp cover the acceptance cases and L3 placement choices.

Static comparison against src/editor/artist126/settings/a126_settings_store.cpp at 5e67f8624 matched all 14 project and scoped fields, project defaults and enumerated choices. py tools/dev/changelog.py check passed for 471 fragments. Native verification awaits Hub registration, editor wiring, L3 instance_mode in the editor store and a build slot.