# 1125: Calibration scenes and reference data

- **Status:** approved for dispatch
- **Authorization:** owner-approved 1.2.5 plan, Hub brief 1125
- **Requirements:** Q-03 via Python tests. Offline only, with no editor commands (R-01, R-07), importer changes (R-06), frame work (Q-04, Q-06) or document edits (Q-05).
- **Decisions:** ADR 0183 for linear pages and UV2. No protocol changes.
- **Implementation:** assigned verification worker
- **PR:** Hub integration pending

## Goal
Give bake, visual and surface testers reproducible targets with independent analytic values.

## Scope
Include portable scene descriptions, explicit reference probes and reversible input mutations. Exclude engine execution, renderer parity thresholds and edits to existing projects.

## Likely files
- tools/ll125/calibration/ and tests/fixtures/ll125/calibration/
- This task and its changelog fragment.

## Acceptance criteria
1. A clean scene agrees with hand-derived light, UV2, surface, camera, reflection and transparency probes.
2. Flipping V, doubling sun intensity, bypassing sRGB decoding and shifting camera each fail the corresponding reference independently.
3. Reloading clean inputs restores agreement. Missing, extra and nonfinite measurements fail closed.

## Tests and checks to run
Python unittest discovery in tools/ll125/calibration, CLI checks and changelog validation. Hub runs joined checks and captures.

## Risks and edge cases
Pin pixel and texture origins, avoid black-only swatches and distinguish analytic samples from measured renderer results.

## Documentation to update
changelog.d/1125-calibration-scenes-and-reference-data.md and fixture usage.

## Outcome
Four local Python tests passed. Independent testing verified all ten arrays,
four isolated defects, clean recovery and rejection of 103 invalid captures.
Read-only review confirmed the defect values and recovery. The primary UV
channel reverses columns to distinguish fallback from a V flip. Joined checks,
native receiver captures and CI remain with the Hub.

## Joined campaign amendment (j1125)
On 0a5b077c5 extend the verification scope with tools/ll125/live/readback/blender*
and a scratch callsite patch for the Hub. At each connected checkpoint read
native applied Blender objects, identity, geometry, UVs, materials, lights,
camera, groups, session, sequence and an unmanaged local control. Preserve
disconnect and reconnect observations. Never substitute sender values for
missing receiver data. Retain partial evidence and report gaps. Coordinate
canonical units and comparison with 1124. Test stage changes, omissions and
recovery with CPU scripts. Real Blender runs and joined verification need Hub slots.

The Blender probe writes inline measurements at 1, 2, 4 and 5. Use
source1.json only to select the first volume group. Check the first peer
against the relay and retain both sessions. The sequence is the receiver's
processed message count, reset on connection. A separate local empty tracks
pre-connect state. Missing data blocks the comparison. The light inverse is
specific to this white point emitter or the receiver's legacy range mapping.
The cube signature tests vertex and UV sets only.

Five CPU mock tests passed with py -3 -B tools/ll125/live/readback/blender_test.py.
Independent testing and review caught missing-property, stale-reference and
nonfinite partial capture failures. Retests passed. Both scratch callsite
variants passed mock runs through the shared normalizer. Hub must apply the
matching patch before staging and verify the native sessions and wire traces.
