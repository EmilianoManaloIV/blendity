# 1529: Connect Settings and Learn

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task U7 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Connect Settings and Learn as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for U7 is the behavior below. Dependencies include U1, C3, I1 and I8.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/editor/hub_settings.h and .cpp, tests/test_hub_settings.cpp, this spec and its fragment. The Hub owns registration and calls from project creation and export. U1 owns the shell.

## Acceptance criteria
1. Expose defaults, storage, performance, export profiles, tutorials, examples and docs. Ensure local settings work offline.
2. Preserve existing project data and unaffected behavior. Use C3 records in separate per-user profile folders with ADR 0223 compare-before-replace. Keep global and engine texture and lightmap choices independent. Expose explicit new-project defaults to the Hub.
3. Render the existing lesson library offline, provide a guided example using New Project, and include local reference documentation.

## Tests and checks to run
Check isolated profiles, explicit inheritance and reset, stale saves, malformed records, template defaults and page navigation in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1529-u7-connect-settings-and-learn.md

## Outcome
Implemented locally in hub_settings.cpp. preferences_page uses the U1 shell, C3 profile records and I8 export summaries. read_preferences, apply_defaults and export_defaults supply new-project and I1 inputs. Learn reads lessons.cpp, including the rooms and materials examples, and routes creation through New Project. See tests/test_hub_settings.cpp for offline UI, inheritance, stale-write and damaged-profile cases. Joined Windows and Linux tests, export wiring and independent review remain with the Hub. No geometry changes.

Local static checks passed at 5e67f8624 with the U7 changes. The fragment audit (py -B tools/dev/changelog.py check) validated 471 fragments. A UTF-8 Python source comparison checked U1 pages(), U3 create_project(), the I1 and I8 headers, all 12 keys in C3 project_settings.cpp, both example IDs in lessons.cpp and whitespace. These checks do not establish runtime behavior.
