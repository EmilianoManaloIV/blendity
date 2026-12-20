# 0858: Visible rig, clip and playback targets

- **Status:** in review
- **Authorization:** owner-approved usability pass, Hub assignment 0858 on d2931eb9
- **Requirements:** R-07, R-08, R-13
- **Decisions:** ADR 0191 and ADR 0045
- **Implementation:** project implementer
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Make it easy to check which character, bone, clip and frame an edit affects. Explain how to recover when an assistant cannot run.

## Scope
- In scope are Rigging, Avatar, Animation and Sequencer context, existing assistant availability and input checks.
- Outside scope are new solvers, key generation, altered timing, changed defaults, formats and assistant activation.

## Likely files
- src/editor/rigging_window.cpp, avatar_ui.cpp, animation_window.cpp and sequencer_window.cpp
- tests/test_animation.cpp and changelog.d/0858-animation-context.md

## Acceptance criteria
1. Identify the actual rig and bone or the missing target. Distinguish clip time from sequence time and expose playback state.
2. An incomplete character has an actionable explanation. Keep switched-off assistant controls hidden as required by ADR 0045.
3. A posed key, scrubbing, playback, stop and Undo keep other tracks intact. Drawing and rejected actions create no keys.
4. Keep existing input routes, target sizes and timing. Verify long names and narrow panels.

## Tests and checks to run
- Hub runs the 0858: filter, animation, editor and relevant rig/sequence groups on Windows and Linux, then CI per ADR 0134.
- Hub runs editor stress in a scratch project. Compare overlap and error counts with baseline.

## Risks and edge cases
No active selection, rigs with missing limbs, a clip rooted above the selected bone, an unrelated track, play versus editor preview, hidden tools, narrow or detached panes and large UI scale.

## Documentation to update
- changelog.d/0858-animation-context.md, with user instructions per ADR 0123.

## Implementation and references
- Rigging resolves the selected skeleton and mesh via rig_root and rig_mesh in src/editor/rigging_window.cpp. Avatar retains puppet_rig_of from src/editor/puppet_ui.cpp. The two headers use the existing active bone object and scene ID. src/editor/animation_context.h shares only text and label presentation.
- src/editor/animation_window.cpp (anim_root, draw_anim_toolbar and draw_animation_window) names the animated root, which may differ from the active bone. The playback tooltip excludes the moving frame number so its hover timer can finish. The record indicator reflects the existing mode. src/editor/sequencer_window.cpp (seq_selected and draw_sequencer_window) gives the selected instance separately from playback. Its ticks, scrub and playhead use seq_x_of and seq_frame_at. Previously draw_anim_ruler applied clip zoom even to the sequence.
- src/editor/assist_prefs.cpp and ADR 0045 retain switch ownership. src/editor/walk_ui.cpp (walk_rig and walk_generate) and src/scene/gait.cpp (analyse) provide the actual leg diagnostic. src/editor/footsteps_ui.cpp checks the chosen path. The physics toolbar uses prerequisites from src/editor/body_ui.cpp, preserving cancellation of a displayed or running result. No mass computation or simulation is started by those checks. Detailed solver errors still belong to their commands.

## Independent fixture
1. Run tests/test_animation.cpp tests_animation_0858. Check a rig with one bone and an unrelated namesake. The two headers must agree. A disabled Walk Cycle click must leave the clip absent and the Undo count unchanged. Check reasons with keyboard focus and brief tips as well as hover. Switch off the assistants and confirm the controls disappear.
2. With recording off, key a hand at frame 10 beside a sibling track. Compare the complete expected clip, play with the held editor clock and scrub, stop and leave preview. Check rest pose, clip bytes, Undo depth and complete pre-key clip after Undo.
3. Show both timelines. Zoom the clip around its middle, then click sequence tick 30. Expect sequence frame 30 and clip frame 17. Compare clip and sequence text before and after. Repeat in narrow detached windows and check the full tooltip during playback with both themes and scales.
4. Check a complete rig with enabled Walk and a real path, manual keys with all assistants off, physics cancellation and the existing animation toolbar wrapping tests.

## Outcome
Implementation and fixtures prepared. Native execution, independent review and publication remain with the Hub.
