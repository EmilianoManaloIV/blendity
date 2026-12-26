# 1080: Material extraction and texture baking

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub 1080
- **Requirements:** R-05 material shading, R-06 asset transfer, R-11 emission, Q-03 through Q-06 tests, worker cancellation and read-only extraction. R-10 filters stay camera-side.
- **Decisions:** ADR 0018, 0020, 0048, 0100, 0123, 0215
- **Implementation:** assigned sender worker
- **PR:** Hub integration

## Goal
Preserve material bindings across Live Link and explicitly bake unsupported mappings for a receiver.

## Scope
Translate resolved material snapshots and Blockout seams. Leave negotiation, persistence, peer overrides, scheduling and GPU display to consumers.

## Likely files
- src/editor/ll125/ll125_textures.h and .cpp
- tests/ll125/test_1080.cpp

## Acceptance criteria
1. Adjacent slots preserve tiling, axis projection, toon properties, independent sharp and smooth widths and named missing image substitutions.
2. Explicit CPU baking evaluates procedural output. An unchanged channel reuses its image and a changed revision regenerates only that channel.
3. Invalid input or cancellation preserves the previous result and retry works. No source edits.

## Tests and checks to run
Hub joined blendity_tests --group ll125_1080 on Windows and Linux, editor and responsiveness stress, four receiver captures and reopen. CPU source checks locally.

## Risks and edge cases
Require per-channel dependency revisions including geometry for projected textures. Lighting-dependent effects require native support.

## Documentation to update
changelog.d/1080-material-extraction-and-texture-baking.md

## Outcome
Base 439a18a3, Surface 3a3abe71. Independent test engineer supplied four tests. Added a fifth for mask falloff and cache mode. Independent reviewer approved after correction of double contact mixing and invalid enum handling. Clang C++17 syntax-only check of sender and tests with upstream Surface header substituted in memory passed. Python verified mask outputs 0,0,.5,0, midpoint roughness byte 128 and 8x8 texel centers. Fragment check passed. Hub still owns joined native execution, asset reuse, performance, receiver persistence and rendering checks. See C:/blab/p125/returns/1080.md.
