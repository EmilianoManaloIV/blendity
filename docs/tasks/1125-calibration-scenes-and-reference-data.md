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
