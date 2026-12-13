# 0715: Reuse Bloom tent sample coordinates

- **Status:** in review
- **Authorization:** Standing owner approval for in-goal task specs above the weekly reserve.
- **Requirements:** R-05, Q-04
- **Decisions:** Preserve the existing four bilinear reads, clamp behavior, floating-point evaluation order and scatter mix. Internal frame-local work reuse needs no new ADR.
- **Implementation:** Implementer, independent test engineer and reviewer. The Hub schedules builds and timings.
- **PR:** [Review branch against main](https://github.com/EmilianoManaloIV/blendity/compare/main...task%2F0715-bloom-tent-coordinates). Verification base #533 (`be3a5dc1`).

## Goal

Reduce the CPU Bloom tent-up stage, the largest measured nonflush cost in both Game-only and split viewport redraws.

## Scope

- In: Reuse X-axis address/weight preparation across the rows of one upsampled level and Y-axis preparation within each row. Keep the four original ordered bilinear color evaluations and final mix intact.
- Out: Changing image dimensions or bright extraction, downsampling, composite, output precision, alpha, quality, cache behavior, or any native GPU filter.

## Likely files

- `src/render/camera_filter.cpp` at `Plane::bilinear`, `tent_up` and the back-up loop in `apply_bloom`.
- Reuse the scoped 0710 observer and exact stock Game and split route inputs. Add only scratch function vectors and a bounded benchmark.
- This task, performance report and the usual changelog fragment if retained.

## Acceptance criteria

1. Derive the same coordinates, clamps and weights from the same expressions and preserve intermediate color arithmetic and tap order. Match HDR and packed output within GCC and both Windows Release flavors. Include odd dimensions, singleton axes, both clamp boundaries, extreme supported scales, zero emission and mixed output domains.
2. Keep temporary coordinates below 64 KiB per invocation. On unsupported widths or unavailable storage use the existing path. Verify the bound, first bound-exceeding width and black/disabled behavior.
3. Compare actual ordinary Game and split redraws in both matched orders, with stock bookends on two distinct cores, 8 GiB and zero swap. Require a repeatable benefit in full frame or measured tent stage beyond same-route stock drift. Preserve no-Bloom and black controls.
4. Verify affected Linux and Windows render and editor suites plus ordinary quick render/editor stress and ADR 0134 CI. Keep independent evidence for real F12 and viewport behavior.

## Tests and checks to run

- Reuse the 0710 Game and true-split captures with full raw output checks. Match forced and unforced ordinals and independently exercise the stored-coordinate branch and fallback.
- Check direct ramps, isolated channel impulses, constant HDR, negative/very bright inputs and stride/edge cases separately from normal timing.
- Verify dependency-free and optional Windows configurations and Linux ordinary app, tests and stress closure before publication.

## Risks and edge cases

- Folding the coordinate arithmetic into one expression or changing point weights can shift clamped edge pixels. Production fast floating-point modes require exact comparisons on their own flavor.
- Reused index and weight storage can add overhead on small levels. Include small and black controls before adoption.
- The two accepted stage orders identify an expensive stage. They leave the realized benefit of coordinate reuse to independent candidate clocks.

## Documentation to update

Record native exactness, bounded storage and isolated measurements, then use the task changelog fragment under [ADR 0123](../decisions/0123-changelog-fragments.md).

## Outcome

The 0710 stage measurements identified tent upsampling as the largest measured Bloom stage. Stock medians were 16.25 and 16.59 ms in Game-only and 20.62 ms in both split orders. [Forward stages](D:/Blendity-agent-scratch/0710-bloom-pyramid-observer/run-b-forward/verified.json) · [Reverse stages](D:/Blendity-agent-scratch/0710-bloom-pyramid-observer/run-b-reverse/verified.json)

The candidate prepares both axes in a single allocation shared by the row workers in `apply_bloom`. The table holds at most 2,047 records of 32 bytes, or 65,504 bytes. At 540 rows, width 1,507 fits and width 1,508 uses the original sampler for that level. Smaller levels can still fit. Allocation failure uses the original sampler for every level. Disabled Bloom and a black bright plane return before allocation. The measured Game-only and split bases use 52,512 and 62,048 bytes. [Source](../../src/render/camera_filter.cpp#L1117) · [Bound and dimensions](D:/Blendity-agent-scratch/0715-bloom-tent-coordinates/scratch-v2/RATIONALE.md) · [Direct fixture](D:/Blendity-agent-scratch/0715-bloom-tent-coordinates/direct-check/vectors.cpp)

All six GCC Release direct runs produced identical 41,628-byte outputs across stock, candidate and forced allocation failure at one and two threads. The fixture checked packed output, untouched input HDR, alpha and stride, unquantized RGB sampler vectors, the width cutoff, singleton axes, clamped edges and black/disabled behavior. Separate real Game-only and split captures matched all 68 raw checkpoints and 192 held or forced ordinals across default and filters-off cohorts with a clean capture guard. [GCC direct receipt](D:/Blendity-agent-scratch/0715-bloom-tent-coordinates/direct-check/exact-a/verified.json) · [Real capture](D:/Blendity-agent-scratch/0715-bloom-tent-coordinates/real-route/run-fixed/verified.json) · [Capture guard](D:/Blendity-agent-scratch/0715-bloom-tent-coordinates/real-route/run-fixed/hub.log)

Against #531 stock, the median redraw frame body saved 8.24 and 7.93 ms in Game-only and 11.08 and 11.97 ms in split in forward and reverse order. Both layouts cleared their matched stock-drift thresholds. Filters-off redraw and held frame differences were within the respective across-order thresholds. The default split held frame was 0.104 ms slower in reverse against 0.093 ms of measured drift. The forward difference was 0.017 ms. [Performance report](../perf/0715-bloom-tent-coordinates.md)

The original dependency-free MSVC Release fixture stopped before its public Bloom vectors with a one-ULP red difference in a fixture-local sampler comparison. Disassembly showed that LTCG regrouped the fixture's legacy sums between the original links. The dependency-free diagnostic reused the engine objects and changed the common fixture entry. The accepted read-only probe observed actual production post-scatter RGB after the worker join and vector swap in those diagnostic PEs and the original optional-library PEs. Per native flavor, six runs matched 70 complete float planes (80,982,096 bytes per run) and all public packed outputs within flavor, including forced allocation failure at one and two threads. The original mismatch and exact proof remain available separately. [Breakpoint receipt](D:/Blendity-agent-scratch/0715-bloom-tent-coordinates/native-direct/raw-linked-witness/original-break.json) · [Native verification](../perf/0715-bloom-tent-coordinates.md#windows-exact-verification)

The combined #533 GCC Release build at base `be3a5dc1` plus Bloom matched the control's 995 unit cases and passed 9,951 lighting, 40,721 render and 4,440 editor checks. Both arms completed the same 26 quick editor-render and 39 responsiveness rows. Coverage includes the path-traced F12 Bloom unit case, filtered CPU viewport stress and rasterized/path-traced F12 stress. [Joined Linux result](D:/Blendity-agent-scratch/0715-bloom-tent-coordinates/joined-gcc/r2/functional/suites-a/summary.json)

Combined Windows Release checks passed on MSVC 19.51.36260. The dependency-free pair passed 55,095 checks per arm and the optional-library pair passed 55,118 per arm with CPU-only devices in both scratch runs. Each flavor matched the stock case and skip lists, completed 26 editor-render and 39 responsiveness rows per arm, and exercised two raster F12 operations and one CPU path-traced F12 operation. The optional run excluded GPU-only OIDN plug-ins from its scratch package. [Dependency-free receipt](D:/Blendity-agent-scratch/0715-bloom-tent-coordinates/combined-clean/r-dep-a/dep/summary.json) · [Optional-library receipt](D:/Blendity-agent-scratch/0715-bloom-tent-coordinates/combined-clean/r-opt-a/opt/summary.json)

Independent review approved the source and scoped report. The full published CI suite follows [ADR 0134](../decisions/0134-local-groups-ci-whole-suite.md).
