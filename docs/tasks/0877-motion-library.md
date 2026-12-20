# 0877: Find offline humanoid motion

- **Status:** in review
- **Authorization:** owner-approved Studio pass assigned by Hub on b515c74b
- **Requirements:** R-13
- **Decisions:** ADR 0199, 0029, 0030, 0103
- **Implementation:** project implementer
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Find original ready-to-use moves and inspect licensing, size and installation state.

## Scope
Offline starter walk and upper-body gesture. Explicit local bounded data-only packs. Browser handoff for Mixamo. No account, automated downloading or repackaging third-party motion.

## Likely files
- src/scene/motion_library.*, animation.*, sequence.*, retarget.*
- src/editor/animation_window.cpp, sequencer_window.cpp, editor.h
- tests/test_animation.cpp

## Acceptance criteria
1. Filter by name, category, source and duration without network access.
2. Report original content source, license, size and installed status. Import only bounded documented packets without executable or external content.
3. Refuse damaged, unsupported and duplicate packs without rewriting existing files. Require one duration row and one complete key per subsequent row. Accept LF and CRLF with an optional final newline.

## Tests and checks to run
Hub runs BLENDITY_TEST_FILTER=0877, animation, assets and editor groups on Windows and Linux, full CI under ADR 0134 and editor stress. Use scratch data only.

## Risks and edge cases
Ambiguous paths, incomplete skeletons, stale previews, empty clips, foreign metadata, incompatible channels, frame boundaries and different rest poses.

## Documentation to update
docs/guides/motion-library.md and changelog.d/0877-motion-library.md. Hub maintains shared indexes.

## Outcome
Reviewed at 4dbfbe99. See src/scene/motion_library.cpp (parse, matches and install), src/editor/motion_browser.cpp and tests/test_animation.cpp (tests_animation_0877). Independent source review approved. Native execution and platform verification remain with the Hub.
