# 1120: Blender render profiles and capture

- **Status:** approved for dispatch
- **Authorization:** owner-approved 1.2.5 plan, Hub assignment 1120 at 439a18a3.
- **Requirements:** R-05 physical camera and colour, R-06 image IO, R-10 ordered effects, R-11 world lighting, Q-03 through Q-06 tests, isolation and off-editor rendering.
- **Decisions:** ADR 0055, 0086 and proposed 0216 (1068).
- **Implementation:** assigned Blender capture worker
- **PR:** Hub integration pending

## Goal
Compare a shared camera in EEVEE and Cycles with separate scene-linear and display evidence.

## Scope
- Explicit background capture from a staged Blender scene. Apply settings on disposable copies.
- Exclude network changes, automatic renders, bake changes, depth synthesis and parity decisions.

## Likely files
- bridges/blender/blendity_livelink/look.py and compare_capture.py
- tools/ll125/tests/1120/ and matching task and fragment

## Acceptance criteria
1. Map horizontal perspective or orthographic lens, aspect, shifts, clips, eye, frame and top-left crop. Reject missing or unsupported settings.
2. Apply locked exposure, sRGB view, optional constant world and linear mist via compositor. Record applied filters. Unsupported effects cannot produce a matching pair.
3. Emit distinct hashed linear float and display byte RGB crops from one render with 1068 metadata. Reject nonfinite, incomplete or cancelled capture.
4. Leave authored cameras, worlds, compositor nodes, layers and render settings intact after success or failure. Retry without replacing previous evidence.

## Tests and checks to run
- Python unittest discovery in tools/ll125/tests/1120 and changelog check.
- Hub Blender slot for both profiles, crop, exposure, mist and restoration on scratch scenes. Joined 1089, 1115, 1117, 1118 and 1132 verification. Editor suites with Hub. No geometry stress changes.

## Risks and edge cases
Blender version differences, silent setting clamps, stale images, linked data, animated overrides and mismatched eye poses.

## Documentation to update
changelog.d/1120-blender-render-profiles-and-capture.md

## Outcome
Implemented on base 439a18a3. Independent test engineer wrote six CPU cases.
Review identified inherited Cycles film exposure and sample subsets, layer world overrides
and ambiguous Render Result names. The temporary copy now locks these Cycles controls,
clears the layer override when replacing its world and requires a unique render-result image.
Seven CPU cases including the added regressions passed with
`py -B -m unittest discover -s tools/ll125/tests/1120`. These use fakes for Blender.
`py -B tools/dev/changelog.py check` passed. Hub engine, joined integration and CI remain pending.
See also the [Blender compositor migration](https://developer.blender.org/docs/release_notes/5.0/migration/compositor_migration/)
and Blender 5.2 bundled scripts startup/bl_operators/clip.py (tracking compositor),
startup/bl_ui/properties_view_layer.py (world override) and addons_core/cycles/properties.py
(film_exposure and use_sample_subset).

### Background fixture
In a Hub engine slot run from the repository root

    blender --background --factory-startup --python-exit-code 1 --python tools/ll125/tests/1120/blender_capture.py

For actual evidence use a dedicated background Blender 5.2 process with default colour configuration.
Open a scratch copy, stage the requested whole frame and active view layer in metres,
and pass the verified per-eye camera to `compare_capture.capture(scene, camera, request, new_directory)`.
The fixture shows the request. Supply measured hardware, shared clock, revision and pose IDs.
The caller verifies them against the evaluated matrix in settings.json. Use seed zero for EEVEE
(fixed native sampling), or a fixed Cycles seed. Use standard or agx. The active layer and local
world stay in effect unless the request supplies a constant linear RGB world. The capture
bypasses the local compositor and disables motion blur and DOF. Only linear mist is composited.
Use an identical filter stack on the reference. Unsupported requests require a matched recapture.
Blender's process-wide Render Result is replaced. Never run this on connect or in an interactive session.

Use destination.json for 1132 full-frame Rec709 pairs and compare.json for 1089 linear-sRGB
colour-only inputs. Both names mean linear Rec.709 here. Retain the raw digest and leave depth
unavailable. The EXR and PNG are full-frame originals, while the RGB files are cropped top down.
Compare actual metadata exactly, including renderer sampling and float precision. Any mismatch
blocks metrics. This task does not collect landmarks, materials, depth or certify parity.
