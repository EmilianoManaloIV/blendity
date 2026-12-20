# 0879: Mask and bake Sequencer motion

- **Status:** in review
- **Authorization:** owner-approved Studio pass assigned by Hub on b515c74b
- **Requirements:** R-13
- **Decisions:** ADR 0200, 0029, 0030, 0103
- **Implementation:** project implementer
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Combine upper-body motion with walking without changing source keys or foot tracks.

## Scope
Optional layers in the existing Sequencer and sampler before IK. Preserve unlayered sequences and media behavior. Bake to a new clip.

## Likely files
- src/scene/motion_library.*, animation.*, sequence.*, retarget.*
- src/editor/animation_window.cpp, sequencer_window.cpp, editor.h
- tests/test_animation.cpp

## Acceptance criteria
1. Expose upper, lower and custom masks, mute, solo, reorder, weights, fades and override or additive relative to rest.
2. Preserve the base root and excluded tracks. Old sequences retain the old sampler. Serialize optional settings and reopen without loss.
3. Exercise Undo, Redo, saved data and baked samples against source movement on two rigs. Verify solo and order with two competing overlays and test fade-out at a trimmed edge.

## Tests and checks to run
Hub runs BLENDITY_TEST_FILTER=0879, animation, assets and editor groups on Windows and Linux, full CI under ADR 0134 and editor stress. Use scratch data only.

## Risks and edge cases
Ambiguous paths, incomplete skeletons, stale previews, empty clips, foreign metadata, incompatible channels, frame boundaries and different rest poses.

## Documentation to update
docs/guides/motion-library.md and changelog.d/0879-motion-layers.md. Hub maintains shared indexes.

## Outcome
Reviewed after adding a valid humanoid, unique name and separate base requirement. See src/editor/sequencer_window.cpp (Motion Layer), src/scene/sequence.cpp (overlay, sample_sequence and bake_motion_layers) and tests/test_animation.cpp (tests_animation_0879). Independent source review approved. Native execution and platform verification remain with the Hub.

### Review regression
Use the same upright rest mapping in the track menu, sampler and bake. Start playback and baking from an inverted pose and compare wrist rotation to the expected overlay. Sampling and baking must preserve the prior pose and its subtree transform version until the result is applied.
