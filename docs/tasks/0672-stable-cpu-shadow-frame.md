# 0672: Keep the cached CPU shadow frame stable within snap buckets

- **Status:** in review
- **Authorization:** The owner approved the performance and correctness batch in the Blendity Hub on 2026-12-03.
- **Requirements:** R-05, Q-07
- **Decisions:** ADR 0026 specifies a snapped viewport projection and exact composition of static and moving casters. Preserve that contract and the tight final-render fit.
- **Implementation:** Rendering implementer with independent test and review. Coordinate with task 0670 if shared rendering files are needed.
- **PR:** Pending. Targets main.

## Goal

Avoid rebuilding the CPU viewport's static shadow layer while objects move within the same snapped shadow frame. Keep every caster in view and retain correct shadows at snap boundaries.

## Scope

- In: Profile and eliminate unintended static-layer invalidation from continuously changing snap residuals in the interactive CPU viewport. Try a conservative fit determined only by the existing center and radius buckets. Keep the selected candidate only if it preserves visual coverage and improves the dense playback trace.
- Out: Offline F12 shadow framing, GPU shadow framing, map size reductions, new quality settings, reducing the number of casters and changes to shading or material semantics.

## Likely files

- `src/editor/render_view.cpp`, in the viewport shadow frame construction and key.
- `tests/test_animation.cpp` or `tests/test_render.cpp` for fixed-frame reference and snap boundary checks.
- `changelog.d/0672-stable-cpu-shadow-frame.md` and performance evidence for a retained change.

## Acceptance criteria

1. A movement inside the same center and radius buckets keeps the stationary layer eligible for reuse when its caster, light and resolution inputs are unchanged. Moving casters still appear at the current pose. Verify invalidation after real center/radius, cast-shadow, material, light and resolution changes.
2. At fixed poses, compare exact depth and projection of the composed map against a freshly rendered full map using the candidate frame. Include motion just below and above center and radius boundaries, revisit a previous bucket, and place an edge caster to detect clipping. Compare receiver silhouettes against legacy behavior and reject coverage or visible shadow regressions. Verify unchanged final-render framing.
3. On the generated dense humanoid, measure static-layer misses, Scene work and full frame p95 in both run orders. Retain the change only if it avoids unnecessary static rerenders and consistently reduces the frame tail without a newly blocked frame at a real transition. Measure at comparable memory, shadow-map resolution and renderer settings. Keep an isolated rig and unchanged view as controls.

## Tests and checks to run

- Start with the existing bit-for-bit full-map versus composed-map test. Add explicit CPU viewport snap-boundary and tight final-render cases.
- Run local Windows and Linux affected groups and the full hosted checks.
- Re-run the native-scratch, two-core, 8 GiB, zero-swap dense playback trace with fixed clip pose captures and quiet timing windows.

## Risks and edge cases

- Snapping the raw center moves the fitted sphere. A stable radius must cover the worst possible center residual in a bucket. Check the actual floating-point residual and fall back to the exact fitted path when the conservative bound cannot be verified. Exercise large-coordinate scenes where quantization roundoff exceeds the ideal bound.
- A changed viewport projection naturally changes depth texel coordinates. Compare full and layered maps at the same candidate projection. Check legacy visual coverage and silhouettes independently.
- Clock-based moving-caster detection and wall-clock playback advance at different rates under instrumentation. Use fixed-clip-pose reference tests and report performance separately.

## Documentation to update

- Record projection coverage, measured cache behavior and retained changes here. Add a round fragment for any landed change.

## Outcome

On the same Linux release object bank at `de24c897`, two tracked 30-frame dense playback traces each rebuilt the layer for 600 stationary casters 24 times while drawing one moving caster. The static rebuild averaged 20.25–20.34 ms as part of a 23.3 ms average shadow update. A second diagnostic split the layer inputs. Each run had 24 projection keys, one stationary-caster key, two snapped center buckets and one snapped radius bucket. The radius after snapping adds the unsnapped center's distance from the snapped center, so the final projection can change inside the same snapped bucket.

The existing layered/full-map depth reference passed three checks on the release app. That attribution run used the pre-change product and prioritized projection-key stability because the redundant clear preceding the cached depth copy accounted for approximately 0.8 ms. [Existing rendering decision](../decisions/0026-minimum-spec-and-quality-tiers.md) · [Frame and static-layer key](../../src/editor/render_view.cpp) · [Depth reference test](../../tests/test_animation.cpp)

An offline replay of the captured keys matches the 24 observed misses in both runs using the current two-entry cache. Replaying only the observed center/radius buckets and stationary inputs gives two cold-cache misses in both runs. This is a count of distinct cache work under the proposed stable key. It does not establish a rendered result or frame-time speedup. Reproduce the miss reduction on an actual compliant projection before claiming the estimated reuse.

A scratch arithmetic check sampled binary32 center rounding. In the large-offset fixture with radius 1.1, the measured center residual was 0.25 despite an ideal-bucket margin of about 0.0595. This requires a numerical fallback or a verified bound before enabling the cached projection. It does not identify a clipping regression in the current renderer. See `shadow-probe/snap-margin-binary32.json` in the scratch evidence.

The dependency-free Windows candidate passed the recentered-coordinate fallback and F12 bounds case. The other fixture passed its cache reuse and transition assertions but failed the exact projection and depth comparison. The first oracle constructed its frame from literal bucket constants. The revised fixture asserts the expected bucket indices and constructs the full-render reference at runtime. It preserves byte-for-byte projection and depth comparisons and prints exact floating-point coefficients on a mismatch. The same product with the revised fixture passed 346 focused, 6,720 animation, and 4,468 editor checks on dependency-free Windows. Optional-library Windows passed 346 focused, 6,724 animation, and 4,481 editor checks. The standalone dependency-free Linux build linked the app and tests and passed 346 focused, 6,724 animation, and 4,447 editor checks.

### Paired dense shadow timing

The fixed-pose trace ran on two distinct WSL cores with 8 GiB and zero swap. The harness matched the pose sequence, caster split, 2048 shadow resolution, and final mesh bytes. The timed phase began after warm-up. Each build rendered the moving caster at all 30 measured poses. Stock rebuilt the stationary layer at all 30 poses in each run. The candidate reused the warmed stationary layer at all 30 in both orders.

| Executable order | Editor work p95, stock → candidate | Scene work p95 | Mean shadow update | Stationary rebuilds |
| --- | ---: | ---: | ---: | ---: |
| Stock first | 148.09 → 115.46 ms | 145.97 → 113.30 ms | 28.28 → 2.85 ms | 30 → 0 |
| Candidate first | 144.60 → 123.76 ms | 142.48 → 121.16 ms | 28.28 → 3.23 ms | 30 → 0 |

Dense peak process-tree memory ranged from 234.2 to 235.1 MiB across all runs. All 30 dense editor steps still exceeded the 6.944 ms frame budget. The isolated control had no stationary rebuilds in either build. Its editor p95 was 10.64 to 10.60 ms in the stock-first order and 10.43 to 11.07 ms in the candidate-first order. Isolated p99 rose in both 30-sample runs. The dense trace verifies warmed reuse. A second paired run used a longer root excursion to cross real fitted bounds. Across both orders it recorded 32 within-bucket pairs, 18 center-only pairs, eight center-and-radius pairs, and two first samples. Within a bucket, the candidate avoided all 26 stock rebuilds and reduced mean editor work by 19.37 ms. Center-only changes rebuilt 14 times versus 18 and reduced mean work by 2.81 ms. All eight combined changes rebuilt in both versions. The candidate averaged 2.73 ms more editor work on these changes, with individual differences from 4.31 ms faster to 13.31 ms slower. No crossing added a new miss of the 6.944 ms budget because both versions already exceeded it. This run verifies transition timing under motion. The focused test independently checks exact composed depth against a fresh map and compares legacy receiver coverage. See scratch `0672-transition/transitions.json` and `0672-transition/native-location.txt`. Raw measurements and the native trace location are in `0672/benchmark.json` and `0672/native-location.txt` in scratch.

The dependency-free Windows and optional-library Windows standalone checks used the revised runtime-constructed exact-depth oracle. Both native Windows variants built the editor and tests on top of PR #522. Each passed 57 overlap scheduling, 70 overlap selection, and 346 shadow checks. Optional-library Windows passed 6,724 animation and 4,485 editor checks. Dependency-free Windows passed 6,720 animation and 4,469 editor checks. The integration retains the independently reviewed renderer and animation-test blobs. Combined Linux built the editor, unit tests and stress executable. The focused groups passed 57 overlap scheduling, 70 overlap selection and 346 shadow checks, followed by 6,724 animation and 4,447 editor checks. The paired quick editor stress runs each completed 1,500 fuzzed frames and 2,674 events with six final objects, zero crashes, zero stale pictures and zero missed changes. These stress runs verified correctness on a shared host. The earlier exclusive runs provide the performance comparison.
