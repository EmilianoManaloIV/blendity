# 0188: Reuse Perlin corner hashes across coherent procedural samples

- **Status:** accepted
- **Date:** 2026-12-19
- **Requirements:** R-04, Q-03, Q-04

## Context
A magnified live stack uses exact per-pixel generators and extra height samples for normals. Smooth Noise hashes eight corners per octave even within the same lattice cell.

## Decision
Reuse only the integer hashes, keyed by all three signed lattice coordinates, independently per thread and octave. Restrict this path to the texture layer periodic fBm caller. Recompute fractions, gradients, interpolation, octave sums and shading at every input. Keep the existing scalar path as reference. The fixed thread-local storage owns no assets and needs no invalidation because the hash has no other inputs.

## Consequences
Misses still compute all eight hashes. Reusing evaluated colours or switching to the baked map would lose detail. Compare actual magnified frames and an image control. The existing layer registry and serialized fields suffice for new finishes.
