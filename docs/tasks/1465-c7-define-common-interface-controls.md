# 1465: Define common interface controls

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task C7 for local implementation
- **Requirements:** Q-03, U-02, U-04
- **Decisions:** reuse ADR 0145 and ui::Context
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Define common interface controls as part of the approved 1.2.7 artist workflow.

## Scope
- Provide reusable IMGUI rows for B1 and U1. The host owns filter text, command execution and project state. Use toolkit focus and popup layers.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/editor/common_controls.h and .cpp, tests/test_common_controls.cpp. Hub owns registration and consumer wiring.

## Acceptance criteria
1. Specify status, search, focus, progress, undo and conflict dialogs. Demonstrate keyboard operation at narrow width and high display scaling.
2. Prefix wrapped status with severity. Show bounded percentage or unknown progress. Search edits live and Escape restores the original. Tab reaches enabled Undo and conflict review. Shift+Tab reverses. Enter and Space activate focused buttons.
3. Keep current by default. Escape and dismissal never apply changes. Require a separate, explicit action for replacement. Disable replacement without details or a handler. Scope controls by stable caller ID and change conflict ID when the preview changes.
4. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Exercise ui::Context on a 300 px canvas at 200% with key and text input, including dismissal, disabled and repeated actions. Hub runs run_common_controls_tests, editor and hci in scratch. No geometry or timed work.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1465-c7-define-common-interface-controls.md

### Hub integration follow-up
The approved adoption repair includes hub_projects_page.cpp, hub_live.cpp and hub_settings.cpp with their existing test groups. Preserve search commit versus Escape, show unknown progress during listing and bridge work, scope Undo to the last saved local profile change, and require a separate decision before backing up and replacing a bridge. Reject stale saves and keep preview revalidation in BridgeTarget::apply.

## Outcome
Implemented the shared rows in src/editor/common_controls.cpp on 5e67f8624. The host supplies the preview revision and revalidates the command at end_frame. No project or history writes in this layer. tests/test_common_controls.cpp defines five cases under run_common_controls_tests (filter "common controls:"). The Hub registered p127_common_controls. Coordinated Windows and Linux execution and review of the integration remain pending. No publication in scope.

Caller isolation repair: conflict now derives its popup from caller scope and revision using Context::id(uint64_t). The independent switching-panels test at tests/test_common_controls.cpp:65 is unchanged. Native execution remains pending.
