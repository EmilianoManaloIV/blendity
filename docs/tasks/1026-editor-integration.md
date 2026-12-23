# 1026: Editor integration

- **Status:** approved
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Own editor state, registration, Inspector entry, menu, console, keymap, Learn, overlay and Auto Colliders hooks. Wire early vertical slices using stubs.

## Scope

Own Editor integration within Authoring. Start inputs from 1008. Additional acceptance inputs from 1020, 1021, 1022, 1023, 1024, 1025, 1032, 1035. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/editor/vg124/integration.h
- src/editor/vg124/integration.cpp
- src/editor/editor.h
- src/editor/editor.cpp
- src/editor/editor_commands.cpp
- src/editor/command_palette.cpp
- src/editor/panels.cpp
- src/editor/scene_view.cpp
- src/editor/world_kit.cpp
- src/editor/lessons.cpp
- tests/vg124/test_1026.cpp
- docs/tasks/1026-editor-integration.md
- changelog.d/1026-editor-integration.md

## Acceptance criteria

1. Reach the full workflow by mouse and keyboard. Verify Escape, focus, selection restoration, disabled states and one Undo. Existing Trigger Box and collider preview controls still work.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Authoring acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and test choices

Use Inspector as the host. Window, searchable palette with shortcut capture, Learn, Auto Colliders and volume_groups route to the same per-editor pages. Keep overlay independent. Reset transient state on document replacement, cancel room preview on close, capture Play events before Stop. Keep ordinary object selection intact. Test console routes, invalid arguments, independent editor state, Escape and focus via frames, disabled mutation in Play, selection preservation and one Undo through a model edit. Joined build, viewport and GPU checks belong to Hub. Independent review follows focused checks.
Hub requested the 1049 manifest_export and manifest_preview console hooks. Check a quoted native companion path, invalid extensions and nonmutating preview.

## Review and verification

Independent test-engineer added five cases in tests/vg124/test_1026.cpp. Independent code-reviewer found detached Escape and Inspector tab dismissal gaps. Moved Escape handling into shared event processing and canceled previews on queued tab close. Re-review found no remaining blocker. The preliminary scratch syntax pass preceded these fixes and later API changes. Hub must run the joined vg124_1026 group, detached-window and keyboard checks, GPU overlay checks and regression suite. Related console paths include volume_groups manage and volume_groups manifest_preview "path.vgmanifest".
