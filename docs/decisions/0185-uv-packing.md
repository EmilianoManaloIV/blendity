# 0185: UV shelf packing choices

- **Status:** accepted
- **Date:** 2026-12-19
- **Requirements:** R-04

## Context
Rotating to every hull edge can dominate a large curved island. A single shelf width can leave large gaps.

## Decision
Keep Pack as default. Quick skips both hull fitting and quarter turns. Compact varies shelf widths at fixed
source-space padding after the first pass. Pick the highest uniform scale, retaining the default on ties.
Share the mask and Adjust Last path. Reuse hull storage and derive quarter-turn bounds directly.

## Consequences
Compact adds a bounded number of linear shelf passes. The original padding remains approximate. Using
rectangular bounds can waste space inside concave islands. Quick keeps aligned artwork upright but may
use less of the tile than rotating it. Neither option changes the automatic unwrap path.
