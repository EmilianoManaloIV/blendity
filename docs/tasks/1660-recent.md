# 1660 Distinguish recent scenes
- **Status:** in review
- **Authorization:** Owner requested desktop workflow fixes.
## Scope and acceptance
After saving the test dome, File > Open Recent listed two indistinguishable DomeBaked.scene entries. Deduplicate equivalent path spellings at load and insertion, keep distinct files with identical basenames, label collisions with folder context and expose path on hover. Preserve order, limit, disabled missing files and deferred opening. Only src/editor/interaction_extras.cpp, src/editor/editor.cpp, tests/test_editor.cpp, changelog.d/1660-recent.md. Verify via scratch tests and mouse. No public changes.

## Implementation
Editor::note_recent_scene compares normalized paths and retains the newest spelling. The preference reader replays entries oldest first. The File menu shows the first differing ancestor, including when projects share Assets/Scenes folders. Long labels use a numbered prefix and elision. The 1660 Open Recent test exercises the preference reader, insertion, tooltip, disabled row and mouse selection. Compilation and verification are with the Hub.

## Combined checks
Full and Lite passed 154 assertions each across six filters in local-build/verification/audit1650. Independent source review approved with a possible slowdown resolving disconnected paths in Open Recent. The earlier test checked the bottom UV row against the top PNG colors. The correction verifies all four quadrants. Full was rebuilt with test_editor.cpp after the earlier filter selected zero tests. Linux evidence is split between linux1661-before-sampler-correction.log and linux1662.log. This is local verification. No PR.
