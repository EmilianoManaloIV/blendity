# 0661: Scan sparse skin weights faster during cache verification

- **Status:** in review
- **Authorization:** Owner approved the draft tasks and ADRs in the Blendity Hub.
- **Requirements:** R-13, Q-07
- **Decisions:** ADR 0124. This changes how an existing membership predicate searches weights.
- **Implementation:** Implementer, test-engineer and code-reviewer roles coordinated by the Hub.
- **PR:** [#513](https://github.com/EmilianoManaloIV/blendity/pull/513), published head `0959c706674cc18771d16e8871eb7e085aa966ba`.

## Goal

Reduce the work required to confirm whether a vertex group binds to a bone on dense humanoids. Keep ordinary cache invalidation and periodic and explicit verification behavior.

## Scope

- In: The positive-finite search through vertex-group weights in skin-key membership, portable edge tests, and profiling with the existing sparse and dense paths.
- Out: Changing edit invalidation, verification frequency, detailed per-vertex binding, weight normalization, pose solving or physics. This task leaves visibility resource and overlay refresh work separate.

## Likely files

- `src/scene/skin.cpp`, the membership scan in `bound_bones`.
- `tests/test_animation.cpp`, phase and pose-cache group tests.
- `changelog.d/0661-faster-skin-weight-verification.md` for architecture and performance notes.

## Acceptance criteria

1. Keep the existing decision for positive finite weights and preserve early exit when a short group or early positive weight decides it. The optimized scan agrees with the existing predicate for signed zeros, signs, finite extremes, infinities, NaNs and positive subnormal handling in the active floating-point mode. Check empty, block-boundary, and tail groups.
2. Verify that stale raw bone renames still recover and supported mesh edits still reach the next key. Explicit verification still runs every kept request. Geometry and binding reuse match the baseline.
3. Build Windows and Linux app and tests. Compare both gestures and both fixtures in alternating quiet-window runs and report skin-key p95, deadline misses, and worst interval. Confirm one spring step per movement and unchanged pose output. Publish measured scope and any remaining misses.

## Tests and checks to run

- Focused animation tests and the animation and editor suites with Blender libraries on Windows and in the dependency-free Windows and Linux builds. Run the focused cases separately with explicit cache verification.
- Scratch comparison of the existing and optimized scan against the scalar predicate and real SideRail vertex groups. Check weights at block and tail boundaries and whole-group parity.
- Card timing across Shinano and SideRail with IK and FK, twelve warm presents and one spring step per movement. Record raw samples and the first movement separately.

## Risks and edge cases

- The scalar floating comparison can treat subnormals according to the runtime mode. Let it decide candidate weights after a portable unsigned bit screen. Preserve support across toolchains and avoid relying on a platform instruction for correctness.
- Time in skin-key verification includes work beyond the scan. An improvement there can coexist with other presentation or overlay spikes.

## Documentation to update

- Task outcome and the architecture and performance changelog fragment under ADR 0123. ADR 0124 retains its verification contract.

## Outcome

The post-0660 extended test measured seven SideRail misses across 600 movements. Five coincided with elevated skin-key time, with a worst measured skin-key duration of 5.09 ms. Previous-scene fence waits stayed below 0.02 ms on those misses. See the [extended cadence trace](D:/Blendity-agent-scratch/0657/0660-extended-cadence/report.txt).

The scratch scan matched the scalar predicate on 13,940 edge placements and groups requested during the verification fixture. In 12 alternating 60-move SideRail runs, per-run skin-key p95 fell from 1.73–2.00 ms to 1.08–1.16 ms. Both IK variants met all 180 deadlines. The optimized FK variant missed one of 180 while the scalar comparison missed zero. Mean FK frame work fell from 11.28 to 10.80 ms, with essentially unchanged mean IK frame work. This isolates a repeatable improvement to skin-key cost. It does not close the 60 fps goal. See the [alternating scratch report](D:/Blendity-agent-scratch/0657/0660-bound-membership-timing/report.txt).

Sources: `src/scene/skin.cpp` for `bound_bones` and the periodic key, `src/core/math.h` for `finite_bits`, and the compile-verified scratch parity report.

Both the app and tests built on all three local configurations. The table includes the new scalar parity, pose, binding reuse and stale-key recovery cases.

| Build | Animation | Editor | Focused explicit verification |
| --- | ---: | ---: | ---: |
| Windows with Blender libraries | 6,378 | 4,478 | 1,167 |
| Dependency-free Windows | 6,374 | 4,469 | 1,167 |
| Dependency-free Ubuntu WSL | 6,378 | 4,448 | 1,167 |

On the RTX 4070 SUPER, the production-object comparison alternated the scalar and optimized scans across four 120-movement cases. Each movement presented a card frame and stepped 57 spring chains once. Per-case skin-key p95 fell from 2.25–2.42 ms to 1.07–1.21 ms. The control missed two deadlines in SideRail FK. The candidate met the budget on all 480 moves, with a worst interval of 14.79 ms. The animation tests separately checked the exact posed geometry. [Timing summary](D:/Blendity-agent-scratch/0657/0661-production-replay-v2/summary.json) · [Quiet-window log](C:/blab/0661-0664-production-gpu.log)
