# 0849: Personal guidance and spacing

- **Status:** in review
- **Authorization:** Owner-approved Studio plan, assigned by the Hub before implementation.
- **Requirements:** R-01, R-07, R-08
- **Decisions:** ADR 0191, ADR 0073, ADR 0123
- **Implementation:** 0849 worker. Shared toolkit edits coordinated with 0850. Hub owns joined verification.
- **PR:** pending Hub integration

## Goal
Make help, viewport text and spacing independently adjustable across projects and window layouts. Let people preview their choices, reset just these preferences and retain the existing controls and keyboard shortcuts.

## Scope
- In scope are four personal settings in Preferences, their visible effects and persistence, safe layout reuse and user guidance.
- Outside scope are changes to document formats, command identity, remapping and action availability.

## Likely files
- src/editor/editor.h and editor.cpp for preference ownership, src/editor/ui.h and ui.cpp for widget behavior, editor_windows.cpp for detached windows, scene_overlays.cpp, command_palette.cpp and custom_panels.cpp.
- src/editor/lessons.cpp and tests/test_editor.cpp for guidance and integration coverage.

## Acceptance criteria
1. Each setting has an immediate visible preview independent of the other three. Legacy preferences keep the prior appearance. Reset restores just these four defaults.
2. Preserve full disabled reasons and clipped labels. Optional hint and label visibility must leave actions and safety messages accessible. Extra spacing never shrinks hit targets or changes scale.
3. Persist choices through restart, project changes and layout reuse. Preserve bindings, user tools and favorites during layout-only import.
4. Cover real controls, both themes, viewport labels and detached contexts with independent test instructions.

## Tests and checks to run
- Hub runs the 0849 filter, editor and hci groups with both library configurations and platform coverage under ADR 0134. Joined editor stress and HCI sweeps cover spacing and overlay regressions.
- Locally check the fragment, source references and whitespace. No local build or launch in this assignment.

## Risks and edge cases
- Reflow during a click, short displays, detached contexts, missing preferences, popup focus, hidden refusal text and old UI files with custom commands.

## Documentation to update
- Learn, changelog.d/0849-personal-guidance.md including README and usability entries, and this spec.

## Outcome
Implemented in the assigned checkout.

## Source references
- ADR 0191 and src/editor/editor.cpp (load_prefs, save_prefs, apply_ui_scale) keep four personal fields with existing per-user preferences. src/editor/workspaces.cpp (apply_guidance, draw_guidance_settings) refreshes existing detached contexts and applies reflow after the frame. See src/editor/editor_windows.cpp (init_window_ui) for new windows.
- src/editor/ui.h (Context::row_h) adds two scaled pixels when requested. src/editor/ui.cpp (Context::tooltip) omits ordinary details after a sentence-ending line break, retaining wrapped lines, full elided names and disabled reasons.
- src/editor/command_palette.cpp (draw_statusbar_hint) keeps the question mark and message actions. src/editor/scene_overlays.cpp keeps the view gizmo and recording indicators when the optional Persp or Iso caption is hidden.
- src/editor/custom_panels.cpp (ui_file_command, valid_shared_dock) reads only the main dock for ui layout <path>. Legacy ui load retains its full behavior, covered by tests/test_input.cpp around line 1268. Personal settings stay outside both UI files and workspace presets. The console accepts ui guidance brief|hints|labels|roomy on|off and ui guidance reset.
- tests/test_editor.cpp (tests_guidance_0849) covers real controls, detached contexts, saved preferences, malformed layouts, ignored foreign tools and multiline hover text. Learn includes these controls in Customizing the Editor (src/editor/lessons.cpp).

## Independent verification
1. Use a fresh scratch BLENDITY_PREFS_DIR and two throwaway projects. Start with a legacy profile lacking all four fields. Record theme, scale, key bindings, custom tool, favorites and layout. Confirm full tips, status hints, the Scene projection caption where space permits and standard rows.
2. At 1024 by 640 and a wider size, repeat on Dark and Light at scales 1 and 1.5. Detach Profiler. In Edit > Preferences, use mouse and then Tab, Shift+Tab and Space on each choice. Verify one effect at a time in both windows where applicable. Text size stays constant, rows grow, lower controls remain reachable by scrolling, and the scene receives no modal keystrokes.
3. Compare ordinary multiline, wrapped, disabled and shortened controls on hover and keyboard focus. Unavailable actions retain the reason and do not run. Hide hints and labels, then open Learn with the status question mark and switch projection with the view gizmo. Check Undo and recording indicators.
4. Switch layouts. Load a scratch UI file containing different keys and tools via Load Layout Only. Verify just the main arrangement changed. Repeat with a broken split and verify no change. Quit and reopen the other project under the same scratch preferences, including a newly detached window. Check all four choices, keys and tools, then Reset Guidance and restart again. Confirm only these four defaults were restored.
5. In a separate scratch profile, use full Load with a trusted file. Verify its bindings and tools import as before and personal guidance survives.

The combined run exposed a second layout transition. Reserve the renderer folder row while locating MoonRay or running its task. Opening Preferences must not move a guidance toggle between press and release. Repeat the first click in a fresh process on Linux and Windows. See src/editor/moonray_ui.cpp and tests/test_editor.cpp.

### Joined verification

The original 1024 by 640 assistant regression caught two switches below the screen. Moving guidance below Assistants fixed that on both platforms. Reserving the renderer row also fixed a Linux first-click failure. Three fresh runs per platform passed 49 checks each. Load Layout Only preserves shortcuts and tools. Physical multi-monitor testing remains open.

Independent source review approved the corrected changes. The final HCI and editor groups passed 2,591 and 5,353 checks on Windows with libraries, 2,586 and 5,357 on Linux without them. The input, Blockout and modeling groups passed before the Preferences row adjustments. Windows quick editor stress reported 1,500 frames, 2,674 events, zero stale frames and zero missed changes. The sweep retained three narrow axis handles. See tests/test_hci.cpp, tests/test_editor.cpp and stress/stress_main.cpp.
