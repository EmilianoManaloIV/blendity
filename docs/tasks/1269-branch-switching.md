# 1269 Branch switching in visual Version Control

- **Status** Approved for dispatch by Hub under the 1.2.6 plan and wiring.json.
- **Requirements** R-01, R-07, Q-06
- **Decisions** ADR 0169 and 0180

## Goal and scope
Preserve unfinished branch work and keep outgoing Live Link updates paused across checkout until the artist reviews the resulting changes. Join the existing Git, branch, accounts and visual comparison producers. No new authentication flow, remote writes or receiver changes.

## Likely files
src/core/project_git.*, src/editor/{editor.h,editor.cpp,version_control.*,branch_picker.cpp,lessons.cpp,livelink_window.cpp,snapshot_ui.cpp}, tests/test_version_control.cpp, tools/artist126/gitwire_checks and matching fragment.

## Acceptance criteria
1. Picker and paged history show tracked branches. Preview the exact target before creating, switching or fast-forwarding. Reject a target that moves after preview.
2. Save and restore work through one confirmed action per operation. Keep project binding, document and collaboration guards, commit exclusions, conflict validation and account checks.
3. Stop Live Link before checkout and workspace writes. Cancellation before confirmation leaves admission unchanged. After a write, block start and tick through failure or reload until deliberate recovery or reviewed sync. Show the actual added, modified and removed paths.
4. Keep Git IO on the worker. Exercise disposable local Git and focused C++ checks plus headless panel tests where available. Hub owns both editor builds, interactive and receiver checks. No geometry stress applies.
