# 0878: Audition a motion without touching the scene

- **Status:** in review
- **Authorization:** owner-approved Studio pass assigned by Hub on b515c74b
- **Requirements:** R-13
- **Decisions:** ADR 0199, 0029, 0030, 0103
- **Implementation:** project implementer
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Scrub and play a selected move on a neutral or selected humanoid before creating a new clip.

## Scope
Use the existing humanoid map and retargeter on isolated scene data. Exclude automatic scene rewiring, IK retargeting and downloading third-party rigs.

## Likely files
- src/scene/motion_library.*, animation.*, sequence.*, retarget.*
- src/editor/animation_window.cpp, sequencer_window.cpp, editor.h
- tests/test_animation.cpp

## Acceptance criteria
1. Use mapped body parts, report missing roles and route corrections to the existing handle map.
2. Play, pause, scrub, loop and vary speed or suppress horizontal travel. Cancel preserves the source scene and assets.
3. Compare two target rigs. Explicit save makes a new independent clip.

## Tests and checks to run
Hub runs BLENDITY_TEST_FILTER=0878, animation, assets and editor groups on Windows and Linux, full CI under ADR 0134 and editor stress. Use scratch data only.

## Risks and edge cases
Ambiguous paths, incomplete skeletons, stale previews, empty clips, foreign metadata, incompatible channels, frame boundaries and different rest poses.

## Documentation to update
docs/guides/motion-library.md and changelog.d/0878-motion-audition.md. Hub maintains shared indexes.

## Outcome
Reviewed with the audition and exclusive output path in src/scene/motion_library.cpp (audition and save_new_clip), src/editor/motion_browser.cpp and tests/test_animation.cpp (tests_animation_0878). Independent source review approved. Native execution and platform verification remain with the Hub.

### Review regression
Map the selected rig from its upright bone rest transforms even if its previous frame was inverted. Compare the selected role report and retargeted keys against the same rig upright. Preserve the source pose and reject invalid mappings with a reason.
