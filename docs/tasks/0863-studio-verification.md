# 0863: Repeat Studio usability and accessibility checks

- **Status:** in review
- **Authorization:** owner-approved 1.2.1 plan, Hub assignment after 0846 through 0862
- **Requirements:** R-01, R-07, R-08
- **Decisions:** ADR 0145, 0191
- **Implementation:** independent verification worker, Hub owns joined execution
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Check that users can find a prerequisite, recover from a missing selection and complete an action across all twelve display settings.

## Scope
- In scope are the 0846 sweep settings, keyboard focus, pointer activation, contrast, cancellation, recovery and destination disclosure evidence.
- The Hub also assigned a focused correction for clipped Edit and Help menu rows in the Linux sweep. Keep the original labels, tooltips and keyboard actions. Size the two menus from the active font.
- Outside scope are command behavior changes, live publishing and native builds by this worker.
- Include the Linux label corrections below.

## Likely files
- src/editor/editor.cpp, tests/test_hci.cpp and changelog.d/0863-studio-verification.md

## Acceptance criteria
1. Use the same three window sizes, two scales and two themes as the full sweep. Record each combination exercised.
2. Verify that keyboard focus stays in view, an unavailable action explains how to recover, both inputs respect the disabled state, and Escape leaves history unchanged.
3. Correct the selection and dispatch exactly once by pointer. Check visible target bounds and theme text contrast.
4. Compare the joined sweep to the frozen baseline. Track recovery and sharing disclosure checks separately from matrix coverage.
5. Open Edit, its Editor Feel submenu and Help on all twelve displays. Both Blender Transform Keys and Welcome must fit inside their menu rows with the usual icon and text margins. Keep the complete captions and the submenu visible.

## Tests and checks to run
- Hub runs the 0863 filter and full HCI sweep on Windows and Linux plus 0860 through 0862 fixtures and editor stress.
- Check the changelog fragment and diff locally.

## Risks and edge cases
A fixture name or recorded label alone does not prove visible pixels. Headless controls do not measure real assistive technology or multiple monitors.

## Documentation to update
- Record execution scope and pending checks here and in the changelog fragment.

## Outcome
Independent source review approved the matrix. The Windows diagnostic build 85ab9adf passed all 253 targeted checks. This covers simulated input, not physical monitor or touch behavior.

### Joined verification checklist

- Run the hci group with BLENDITY_TEST_FILTER=0863. Require twelve distinct settings and no failures. The Inspector Position row uses the actual layout. The separate 0854 test exercises the last scrub pixel and first numeric pixel on an isolated field. Contrast covers normal and dim text on panels only. The command test uses Quick Favorites and the palette. It corrects selection by command.
- Repeat hci with BLENDITY_TEST_FILTER=the live sweep, BLENDITY_SWEEP=full and BLENDITY_SWEEP_OUT set to a fresh scratch JSON path. Compare findings by kind and distinct key with [0846](0846-studio.md). The baseline had 2,188 screens and 14,214 observations of three narrow handles. Report dropped screens, controls without keyboard stops and remaining narrow handles independently. The full sweep records several categories without asserting them.
- Run the 0860 filter in tests/test_editor.cpp for dirty cancellation, separate recovery saves and export review. Run 0861 in tests/test_version_control.cpp and tests/test_livelink.cpp for staged file disclosure, branch destination and reconnect. Run 0862 in tests/test_input.cpp for restored shortcuts and detached tools. These fixtures use their own sizes. They do not establish twelve-setting coverage of all destinations.
- Compare Windows and Linux results at the same integrated revision. Record native keyboard and pointer behavior, visual clipping, physical touch and detached monitor findings separately. The 528 static inventory records are a coverage guide, not a count of successful interactions.

The source diff passed whitespace validation. Repository changelog validation at base 2384b619 stopped on the 0868 heading. The Hub has been notified.

The joined static inventory contains 530 IDs. Comparing by ID preserved the 528 baseline entries and added dialog:ConfirmExport and picker:motion_browser/open_path/Review_Local_Pack. All four tools/test_studio_inventory.py tests passed. Keep the historical TSV unchanged.

The first Windows sweep on 85ab9adf reached 2,212 screens in twelve configurations versus 2,188 at baseline. No narrow-handle observations remained. The only two findings concerned missing help for Remove Compound in the 1920 by 1080 Light and Dark views. Added help on removal, confirmation, cancellation and preview actions. Recheck the same settings after integration.

### Linux menu follow-up

The Ubuntu receipt `~/joinb3343341/sweep-a3ec.json` recorded 36 clipped rows. The Blender Transform Keys label exceeded 238 pixels at scale 1 and 358 at 1.5, both in Edit and with Editor Feel open. Welcome exceeded 228 and 343 pixels respectively. Repeat the 0863 filter and full sweep on both systems. Require zero clipped observations for these three screens. Joined rerun pending.
## Linux label follow-up

The Ubuntu a3ec6f29 sweep (joinb3343341/sweep-a3ec.json) recorded 202 elided captions. Edit Origin with Handles accounted for 176. The other 26 covered Render, Editing and Live Link at 1024 by 640 with scale 1.5 in both themes.

- Preserve the actions and their help. Keep full origin and sequence captions when they fit, with shorter descriptive text in narrow panes. Preserve the visible Escape hint during origin editing.
- Wrap Render and Editing controls according to measured font widths. Give bridge project names enough room and keep the Live Link controls accessible in a narrow dock.
- Exercise the affected controls in the HCI tests. Repeat the full Linux and Windows sweeps, compare the same twelve settings and check existing keyboard and pointer paths. Hub verification pending.

### Joined layout verification

At 60c8cff6 the 0863 filter passed 513 checks on each Windows build and Ubuntu. The 0493 keyboard and layout filter passed 631, 0851 passed 59 and 0854 passed 87 on each. At 1024 by 640 and 150 percent scale, the three position handles met the original size threshold under both Linux themes.

The full sweep produced an empty findings array for all twelve settings on each build. Windows exercised 2,212 screens per build. Linux exercised 2,200, with zero clipped labels, elided labels or undersized handles compared with 36, 202 and 2,142 at a3ec6f29. The count is specific to the sweep rules. Separate physical touch, detached monitor and native keyboard testing remain open.
