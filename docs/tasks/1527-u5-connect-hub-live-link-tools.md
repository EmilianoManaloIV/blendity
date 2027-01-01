# 1527: Connect Hub Live Link tools

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task U5 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Connect Hub Live Link tools as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for U5 is the behavior below. Dependencies include U1, C6.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/editor/hub_live.h and hub_live.cpp, tests/test_hub_live.cpp and src/editor/ll125/ll125_installer.h and .cpp (Hub-approved review finding 1). Hub owns registration and U1 owns hub_shell.h.

## Acceptance criteria
1. Show the four bundled versions and engine requirements from bridge manifests and the ll125 installer. Use the U1 live_link_page factory without an Editor or listener. Keep session capabilities unconfirmed until connected (ADR 0211).
2. Preview an explicit project folder or Blender extensions folder and version through ll125::install_bridge. Show installed state, compatibility and planned changes. Invalidate on edits. Only an explicit install or backup and replacement may write. Keep Blender activation manual (ADR 0086 for target layout).
3. Preserve existing project data and unaffected behavior. Bind approval to the exact planned paths and their old and new bytes. Reject stale approval before backups or writes even when version, counts and summary match. Include engine project settings and local modifications. Require a fresh preview and explicit confirmation after a mismatch. Check inside install_bridge before creating any folder or backup. Keep legacy callers working.

## Tests and checks to run
Use disposable bridge and project fixtures for four previews, install, repeat, incompatible versions, modified files and stale targets. Exercise shell browsing with real events. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1527-u5-connect-hub-live-link-tools.md

## Outcome
Implemented in hub_live.cpp (live_link_page, BridgeTarget::preview and apply). The page uses the existing ll125 installer and an offline C6 capability report. BridgeTarget::apply passes its reviewed BridgeResult into install_bridge. The installer checks the report and SHA-256 digest of the canonical root, engine, versions, project settings, ordered file paths, existence and before/after bytes against the actual plan before directories, backups or writes. Existing non-Hub callers retain their direct action path.

Static checks on 2026-12-28 matched all four bundled manifests at 1.2.6, U1 and C6 signatures, offline source checks and unique fragment anchors. py -B tools/dev/changelog.py check passed 471 fragments. The five cases in tests/test_hub_live.cpp await integrated Windows and Linux hub_live and editor runs. HUB.md reserves builds and native execution. No geometry stress applies. Hub owns shared wiring, independent verification and review.

U5 review finding 1 addressed in source. tests/test_hub_live.cpp retains the independent cases and same-summary changes to Godot settings, source and local edits. Refusals must leave backup counts unchanged. Fresh approval must back up the latest local bytes. Changelog and patch checks only, pending a Hub build slot.
