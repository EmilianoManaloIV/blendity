# 1497: Respect engine overrides

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task I7 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Respect engine overrides as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for I7 is the behavior below. Dependencies include I1, C6.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/image/import_overrides.h, src/image/import_overrides.cpp, tests/test_import_overrides.cpp, with shared registration coordinated by the hub.

## Acceptance criteria
1. Test automatic, enforce and export-only behavior for project and asset settings. Distinguish manual changes from the importer’s last applied values.
2. Use C3 import_mode by default, with an optional asset mode taking precedence. Use I1 fields for one texture or lightmap at a time. Require the matching C6 capability (ADR 0211) and managed ownership for writes.
3. Automatic initializes new assets and updates fields matching confirmed history. Preserve divergent fields, missing history and unreadable existing values. Enforce repeats compatible writes. Export only, invalid modes and unsupported receivers make no changes.
4. Advance only successfully applied fields from native readback. Keep previous values on failure or skipped fields. Adapter persistence, asset identity, live wiring and registration belong to the hub and adapters.
5. Hub-approved C6 repair covers paired texture receivers and hello offers under bridges/{blender,godot,unity,unreal}, their regression fixtures and tests/test_blender_qualification.py. Use final import_mode, preserve local overrides on automatic and omitted directives, reject unknown modes and keep preview and ownership guards. Export dimensions, compression and format arrive encoded in the payload.

6. Hub-approved sender repair includes src/core/project_settings.cpp, editor artist settings, panels, lessons, export_session, livelink and tests/test_export_session.cpp. Save explicit project and texture choices, inherit after reset and check the final directive after changing settings or reconnecting with different capabilities.

7. C6 recheck repair approved by the Hub. Signal export_only on final textures to peers with import support. Preserve legacy omission. Verify empty and managed Godot bindings and check equivalent receiver paths in Blender, Unity and Unreal.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1497-i7-respect-engine-overrides.md

## Outcome
Local candidate on 5e67f8624. import_overrides::plan and confirmed implement the policy and readback rules. tests/test_import_overrides.cpp covers mode precedence, manual changes, partial success, absent history, ownership and missing capabilities. Clang C++17 syntax-only checks against I1, C3 and C6 headers passed. py tools/dev/changelog.py check passed for 471 fragments. No geometry or stress impact.

The C6 repair connects final paired texture directives to Blender color space, Godot binding and normal maps, Unity samplers and Unreal transient textures. Nine offline tests in tests/test_blender_qualification.py passed. Clang C++17 syntax checking passed for bridges/unreal/tests/ProjectSync126.cpp. Native tests remain pending. An explicit export_only final preserves existing bindings. Receivers without import support retain legacy omission. The sender now resolves platform, shared texture and project import modes for each new job. The paired socket fixture in tests/test_export_session.cpp covers changed settings and reconnect. Execution and native persistence remain Hub integration checks. Windows and Linux runtime checks await the Hub slot, followed by independent verification and review. See C:/blab/p127/returns/I7-api.md and I7.md.
