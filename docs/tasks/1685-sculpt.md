# 1685 Idle Sculpt Escape outside the viewport
- **Status:** in review
- **Authorization:** Owner requested application-wide mouse testing and repairs. Local only.
## Acceptance
In SampleScene after a Sculpt Draw, clicking status Undo then pressing Escape left Sculpt active. Make idle Escape leave Sculpt even over the status bar. Preserve priority for focused inputs, popups, active strokes, gestures and nested tools. No new key binding. Exercise real mouse and keyboard events with the pointer outside Scene and pin cancellation precedence.
## Ownership
|Role|Paths|
|---|---|
|Implementer|src/editor/sculpt.cpp, tests/test_sculpt.cpp, this task and changelog.d/1685-sculpt.md|
|Independent test engineer|same test after implementation|
|Reviewer|read only|
|Hub|shared builds and desktop|
No overlap with 1686. Hub owns all builds.

## Implementation and verification
The idle branch in `Editor::sculpt_update` now accepts Escape without a hover. An active interaction, focused field, popup, dialog, quick menu or nested tool keeps priority. Stroke initiation still requires a Scene hover. The remesh and gesture cancellation paths run as before.

The `round 1685` filter in `tests/test_sculpt.cpp` covers a Draw stroke, status Undo and Escape over the same button, plus gesture, stroke, field, brush picker and transform precedence. Hub verification is pending.
Independent review approved. Windows Full and Lite each passed 23 focused checks. Linux passed four cases including cancellation precedence. Lite desktop replay returned to Object mode over Undo. See local-build/verification/audit1650/*1685*log.
