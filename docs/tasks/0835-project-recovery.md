# 0835: Whole projects and incremental recovery

- **Status:** in review
- **Authorization:** Owner assignment for project workflow and architecture improvements, 2026-12-19.
- **Requirements:** R-01, R-07
- **Decisions:** ADR 0182
- **Implementation:** Dedicated workstream, separate test engineer and independent review. Hub joins shared files.
- **PR:** [#544](https://github.com/EmilianoManaloIV/blendity/pull/544)

## Goal
Create, open and save project folders with a manifest, assets, settings and scenes, remember the active scene and expose GitHub setup on entry. Keep incremental recovery points every ten minutes.

## Scope
Keep legacy folders usable and explicit scene operations available. Persist a portable project manifest. Write recoverable snapshots outside tracked assets, never silently overwrite on startup, preserve other scenes. Keep unrelated tools and project data intact.

## Likely files
src/editor/editor.cpp, editor.h, project* and startup actions, src/core/project* except Git, tests/test_editor.cpp, docs/guides/projects.md. Coordinate editor entry points and Learn with the Hub.

## Acceptance criteria
1. Create, open and save project folders with a manifest, assets, settings and scenes, remember the active scene and expose GitHub setup on entry. Keep incremental recovery points every ten minutes.
2. Keep legacy folders usable and explicit scene operations available. Persist a portable project manifest. Write recoverable snapshots outside tracked assets, never silently overwrite on startup, preserve other scenes.
3. Verify creation, saving, reopening and selection across multiple scenes, unsafe paths, an interrupted checkpoint, bounded retention, elapsed time, no-op ticks, Play and recovery with Undo safety.
4. Accept scene and recovery paths through an alias of the project root, including macOS /var and /private/var. Preserve the manifest's relative path, reject linked folders below the project root and restore inline materials as unsaved copies. Exercise a directory alias in disposable projects on POSIX.

## Tests and checks to run
Verify creation, saving, reopening and selection across multiple scenes, unsafe paths, an interrupted checkpoint, bounded retention, elapsed time, no-op ticks, Play and recovery with Undo safety. Run the affected groups and editor on Windows and Linux, the full suite in CI and relevant geometry stress with a baseline. Use disposable projects.

## Risks and edge cases
Recovery is separate from manual saves. Incomplete writes cannot displace the last good file. Avoid automatic restore over current work.

## Documentation to update
ADR 0182, Learn, user instructions and changelog.d/0835-project-recovery.md with the README section under ADR 0123.

## Outcome
[Projects and Recovery](../guides/projects.md) explains the portable Blendity.project manifest, explicit Save Project, opening another project in its own editor, and restoring a separate unsaved copy. Ten-minute checkpoints retain up to 24 distinct scene snapshots in .blendity-recovery. External dependencies must travel with the project. Play, shared sessions and unsafe edit states defer capture.

The Windows editor with optional libraries passed 158 focused checks. See tests/test_editor.cpp and src/core/project_files.cpp for startup, preserving earlier files on a failed write, recovery rotation, material isolation and restore. Tests simulate interruptions at the file boundary. Physical power loss was not tested.

For [PR #544](https://github.com/EmilianoManaloIV/blendity/pull/544), Linux passed 175 focused checks including the macOS-style project alias and linked-folder refusals. Windows passed 158 with and without optional libraries. The live interface sweep passed on all three local builds after adding LAN help and fitting the Setup tab to its available width.
