# 1112: Godot render profiles and capture

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, round 1112, base 439a18a3
- **Requirements:** R-05 renderer and camera, R-06 image interchange, R-10 filter disclosure, R-11 GI context, Q-03 tests, Q-04 and Q-06 bounded on-demand work, Q-05 read-only scene
- **Decisions:** ADR 0055, 0210, 0123 and planned 0216 look contract
- **Implementation:** assigned Godot worker
- **PR:** Hub stack

## Goal
Export a display image and its applied camera and quality settings for comparison across three Godot renderers.

## Scope
Inspect effective camera and world environment without modifying either. Report renderer limitations and export a caller-selected, already rendered viewport on demand. No protocol, UI, bake, scene edits or automated camera switching.

## Likely files
Godot add-on render_profile.gd and capture.gd, tools/ll125/tests/1112/.

## Acceptance criteria
1. Report Forward+, Mobile and Compatibility effect differences and reject unknown profiles.
2. Distinguish two camera poses and lenses, honor camera overrides and preserve existing WorldEnvironment.
3. Export bounded mono display PNG with JSON evidence for a stable active camera and quality settings. Reject stale cameras, invalid context and unsupported capture without replacing previous output.

## Tests and checks to run
Exercise profile table, two-camera fixture, failure and repeat export. Hub schedules actual GPU captures, joined Live Link, package, editor and stress checks.

## Risks and edge cases
Headless rendering, automatic exposure, unsupported projections, local filters, renderer fallback and interrupted writes must not imply a match.

## Documentation to update
changelog.d/1112-godot-render-profiles-and-capture.md

## Outcome
Base 439a18a3. Independent test engineer supplied tools/ll125/tests/1112/test_capture.gd. Copy it alongside addons/ in an isolated Godot project and run with --script res://test_capture.gd headless and then with a display for each --rendering-method. Verify the effective profile against the requested one. The 128 × 64 fixture expects red and blue backgrounds and a 9 mm horizontal lens at 90 degrees vertical FOV.

Standalone gdtoolkit 4.8 grammar (ASCII identifiers) accepted both modules and the fixture. Source inspection checked v1 field coverage. No Godot type checking, GPU readback, timing, packaging or joined comparison claim until Hub execution. Require a frozen scene and clean, continuously drawn viewport. A missing manifest marks incomplete output. Treat local effect settings as unverified until measured. Normalize pose and quality conventions and verify denoising before cross-engine comparison. No linear, stereo or depth capture.
