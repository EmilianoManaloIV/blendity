# 0200: Masked sequence tracks

- **Status:** accepted for assigned scope
- **Date:** 2026-12-20
- **Requirements:** R-13

## Context
Higher Sequencer tracks currently replace all supplied channels. A full humanoid gesture can therefore erase a walk.

## Decision
Keep ordinary track sampling and bar crossfades. Make a track an explicit overlay with an upper, lower or custom mask. Apply overlays in track order to the underlying keyed bone rotations before IK. Keep root travel, hips and other properties on the base. Override blends toward the overlay. Additive applies a rest-relative turn. A muted layer contributes nothing. Solo filters overlays while preserving the base. Store optional settings in extension rows and omit defaults. Bake by sampling the same pre-IK channel values to a new clip.

## Consequences
Legacy tracks keep their serialized form. Old readers cannot reproduce layer weights. Mixing is limited to supported humanoid rotation tracks. No IK baking or resampling of source assets in place.
