# 1065: Bake payload specification

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, brief 1065 at 439a18a3
- **Requirements:** R-05 linear rendering, R-06 mesh interchange, R-11 baked GI, Q-03 CPU tests, Q-04 and Q-06 bounded worker processing. R-10 camera filters excluded from radiance. Q-05 no scene edits.
- **Decisions:** ADR 0213 extending 0010, 0114, 0118 and 0183
- **Implementation:** assigned contract worker
- **PR:** Hub integration

## Goal
Let receivers verify baked samples and their exact surface mapping before replacing a binding.

## Scope
Versioned atlas page and placement contract, CPU codec and validation. Transport, native conversion, job scheduling, legacy changes and scene writes remain outside this round.

## Likely files
src/scene/ll125/ll125_atlas.{h,cpp}, tests/ll125/test_1065.cpp

## Acceptance criteria
1. A flipped UV and mirrored triangle retain placement and corner identity across reload.
2. Indirect and direct-inclusive HDR swatches remain distinct, with optional direction and mask data.
3. Missing companions, stale or damaged data and invalid bounds fail atomically.

## Tests and checks to run
Isolated C++17 round trips, malformed inputs and recovery. Independent testing then review. Hub runs joined Windows and Linux groups, CI and applicable stress per ADR 0134.

## Risks and edge cases
Avoid double lighting, double flips, unbounded allocation and silently dropping promised channels. Preserve previous peers and local assets.

## Documentation to update
docs/decisions/0213-ll125-atlas.md and changelog.d/1065-bake-payload-specification.md

## Outcome
Independent Python fixtures verified eight flag combinations, mirrored placement, binding reload and 832 truncated prefixes. Native group ll125_1065 and joined receiver checks remain with Hub. See C:/blab/p125/returns/1065.md for review evidence.
