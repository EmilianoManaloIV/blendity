# 0697: Reuse ray coefficients during CPU realtime lightmap baking

- **Status:** in review
- **Authorization:** The active performance goal and the owner's standing in-goal approval apply within the weekly reserve.
- **Requirements:** R-05, Q-04, Q-06.
- **Decisions:** None for immutable scratch owned by one existing synchronous batch. Record an ADR before changing persistent cache ownership, worker scheduling, publication or the GPU contract.
- **Implementation:** Independent producer, raw-output verifier and reviewer. The Hub owns build reservations and integration.
- **PR:** [Review branch against main](https://github.com/EmilianoManaloIV/blendity/compare/main...task%2F0697-realtime-lightmap-ray-coefficients).

## Goal

Reduce CPU realtime lightmap gather work by reusing the hemisphere coefficients used by many texels in the same batch. Preserve the existing GI result, visible lightmap updates and CPU fallback.

## Scope

- In: Precompute the same per-ray coefficients for the current lightmap batch's sanitized ray count and sixteen set rotations. Use bounded, immutable scratch in the existing CPU gather worker group. Include preparation in ordinary performance comparison.
- Out: Persistent caches, fewer rays, changes to per-pixel GI, quality or precision changes, GPU work, publication order, chart construction and other bake paths.

## Likely files

- `src/render/voxel_gi.cpp` and `src/render/voxel_gi.h` for reusable exact coefficient generation and the optional CPU lightmap call path.
- `src/render/realtime_lightmap.cpp` for batch-local ownership inside CPU gather and existing GPU fallback.
- `tests/test_lighting.cpp` only for a suitable exact production route absent from existing evidence. Task and changelog fragment if retained.

## Acceptance criteria

1. Preserve the source arithmetic for each ray count and set, basis, accumulation order and fallback. Recheck the existing 913,920 arithmetic values and 1,440 linked gathers at release flags on both toolchains, plus near-surface, empty and invalid-input behavior. Standalone arithmetic timings stay distinct from product timing.
2. Compare original and candidate raw CPU lightmap samples, intermediate cursor and complete published RGB/sky pages, UVs and chart entries. Require a genuine positive RSM bounce and partial sky, signed-zero/nonfinite guards where applicable, real CPU-only and GPU-unavailable fallback, actual 16/32 and an intermediate supported ray count. Preserve no-op settled, empty, under-budget and partial batches and show that any bounded scratch is discarded before return.
3. Measure complete gather batch work, preparation time, publication and containing fresh and held Editor frames in both ordinary orders under two physical cores, 8 GiB and zero swap. Compare stock drift, 16,384-sized pages and a small update. Retain only with repeatable batch benefit and unchanged visible/runtime controls. Track 6.944 ms misses without inferring display cadence from a headless measurement.
4. Verify affected lighting, render and editor groups, quick applicable stress and exact combined Linux plus both Windows release configurations. Full hosted CI runs under ADR 0134.

## Tests and checks to run

- Existing linked gathered-reference and exact arithmetic witnesses, previous real 0688 dense positive Atlas control, one live small comparison and combined affected groups.
- Use scratch projects, profile and trash only. Preserve exact stock and candidate compiler and ordered input manifests.

## Risks and edge cases

- Release arithmetic contraction, instruction selection and trig optimization can change raw output even when source formulas match. Use exact output rather than a tolerance to retain the optimization.
- Table setup may outweigh savings for a small batch. Verify the existing CPU fallback if GPU dispatch fails, including actual effective ray count and an empty or finished page.
- No worker keeps a reference beyond the current synchronous gather. Avoid global, per-frame or shared mutable coefficient state.

## Documentation to update

- Record linked equivalence, arithmetic-only and ordinary measurements separately. Add `changelog.d/0697-realtime-lightmap-ray-coefficients.md` under ADR 0123 only for retained production code.

## Outcome

The reviewed change prepares 16 sets of up to 32 local-frame ray coefficient triples in a 6 KiB table owned by one synchronous CPU gather. Batches below 32 texels use the scalar route. The frame and batch improvements were measured on #528. Direct and dense raw outputs and the ordinary lighting, render and editor groups passed on #531 Linux and dependency-free Windows. The #531 optional historical PE replay rejection remains recorded.

The same three reviewed file blobs compose on #534 at product tree 652b057a3946006868012cf12e32a86310d389f5. Both clean Windows release configurations built and their current stock editor replays passed. Independent Windows raw comparisons passed in both flavors, including the posed Scene and published atlas. All 24 ordinary Windows children exited zero. Both original suite wrappers exited 1 on unequal elapsed-time flags in Filters. The corrected offline CPU functional comparator accepted both flavors from the same 24 child receipts. It validates each reported flag against its own elapsed-time inputs and retains every stock and candidate value. The benchmark report links both scoped summaries and the original failures. Joined Linux direct, dense and ordinary receipts passed. The Hub owns integration and publication. [Benchmark and verification evidence](../perf/0697-realtime-lightmap-ray-coefficients.md)
