# 1067: Material channel specification

- **Status:** approved for dispatch
- **Authorization:** owner 1.2.5 plan, Hub brief 1067
- **Requirements:** R-05 material colour, R-06 interchange, R-11 emission. R-10 camera filters stay downstream. Q-03 CPU tests, Q-04/Q-06 bounded work, Q-05 no edits.
- **Decisions:** ADR 0055, 0207, 0215
- **Implementation:** assigned contract worker
- **PR:** Hub integration pending

## Goal
Share one interpretation of sampled material channels across Live Link receivers.

## Scope
Define a versioned CPU contract, pixel decode and validation. Extraction, transport, storage, renderer mapping and UI belong to consumers. Preserve legacy peers and destination overrides.

## Likely files
src/scene/ll125/ll125_surface.{h,cpp}, tests/ll125/test_1067.cpp.

## Acceptance criteria
1. Decode an asymmetric RGBA8 tile with sRGB RGB and linear alpha, detail and emission. Data stays linear including metallic ramp, roughness, height and separate seam masks.
2. Specify tangent normal sign, per-map UV transform order, alpha modes including cutoff equality, sidedness and independent seam weights.
3. Reject unknown versions, mismatched encodings and invalid transforms or parameters. A rejected sample leaves prior output intact and a subsequent valid sample works.

## Tests and checks to run
CPU group 1067 including invalid and recovery cases. Hub runs joined builds and receiver matrix. No geometry or stress path changes.

## Risks and edge cases
Double gamma, mirrored textures, flipped green, NaN and conflating opacity with seam coverage.

## Documentation to update
ADR 0215 and changelog.d/1067-material-channel-specification.md.

## Outcome
Implemented with three independent tests in ll125_1067. Python checked colour and ramp arithmetic and changelog.py check passed. Native runs and joined verification remain with Hub. Review evidence follows in the Hub return.

## Joined Windows endpoint regression

Preserve the exact white endpoint for sRGB channels under optimized MSVC. Keep all intermediate colors on the standard conversion and retain the exact recovery assertion for the seam and base color. Verify base, emission and detail for all three components.
