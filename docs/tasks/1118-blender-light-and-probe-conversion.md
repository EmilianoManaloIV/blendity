# 1118: Blender light and probe conversion

- **Status:** in review
- **Authorization:** owner approved 1.2.5 plan, Hub assignment 1118
- **Requirements:** R-05 lighting, R-06 Blender interchange, R-10 preserve camera filters, R-11 GI provenance, Q-03 tests, Q-04/Q-06 bounded updates, Q-05 undo through receiver
- **Decisions:** ADR 0055, 0086, 0123, 0134 and 1066 radiometry contract
- **Implementation:** assigned Blender implementer
- **PR:** Hub integration

## Goal
Receive tagged lights and rotated environments in EEVEE and Cycles with explicit physical assumptions. Explain how to replace unsupported probes locally.

## Scope
- In: 1079 bodies through 1115 negotiated handler, conversion and guarded application to managed data.
- Out: legacy dispatcher changes, baking, texture transport, automatic project settings or replacing authored nodes.

## Likely files
- bridges/blender/blendity_livelink/photometry.py
- tools/ll125/tests/1118/

## Acceptance criteria
1. Map sun, point, spot, rectangular and elliptical panels, shadow controls, scene axes and full spans. Check 100 cd at 2 m (25 lux equivalent), power and rotated HDRI numerically.
2. Reject bad units, invalid frames and cones before writes. Preserve local edits and avoid duplicate legacy lights on replay.
3. Mark both probe kinds and captures as metadata with engine-specific remedies. Never claim a native bake.

## Tests and checks to run
Run isolated Python tests including recovery, then independent testing and review. Hub verifies joined 1066/1079/1115, Blender 5.2 save, undo, reconnect and rendering in both profiles, packaging, platform suites and stress per ADR 0134.

## Risks and edge cases
Assumed units, RGB efficacy, range and shadow differences, double application of scale, missing image resources and stale probe data. Avoid synchronous file loads or decoding probe arrays.

## Documentation to update
changelog.d/1118-blender-light-and-probe-conversion.md

## Outcome
The conversion uses 683 lm/W as an ideal white reference before tint. This is an
approximation for RGB renderers. Spot energy describes the unmasked point source.
Panel power uses the full evaluated spans, with local size corrected for the current
parent transform. Legacy object messages own placement. One emitter is supported per
managed owner. Empty lists disable it and multiple poses keep the previous state.
Unmarked existing lights need a fresh managed object before updates can resume.

Run from the repository root with Python 3:
- `py -B tools/ll125/tests/1118/test_photometry.py` passed nine CPU cases.
- `py -B tools/ll125/tests/1118/dispatch.py` passed using the 1115 stream directory
  as its optional argument. A simulated scene received a spot, metadata-only probe,
  unresolved HDRI fallback and a stale session rejection.
- `py -B tools/dev/changelog.py check` checked the fold anchors.

The current sender has no verified HDRI asset ID. The existing world path handles
orientation until a resolver marks a fresh graph with `mark_world(world, asset_id)`.
The independent test found two legacy overwrite cases. Missing fingerprints now
protect saved lights and replay cannot overwrite a converted light in the same
session. Review also caught the always-on Blender node flag and potential stale
scale. Compare the managed graph and derive scale directly from local transforms.

Hub still needs the joined sender, receiver, packaging and Blender run. Use
`blender -b --factory-startup --python-exit-code 1 --python tools/ll125/tests/1118/background.py`
in an isolated slot for both engines, a generated floating-point HDRI, panel dimensions
and save/reopen. This checks RNA values only. Rendered agreement, live reconnect,
undo and platform CI remain separate checks.
