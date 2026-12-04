# 0666: Bound CPU transparency work under a two-core budget

- **Status:** in review
- **Authorization:** The owner assigned the two-core 144 FPS performance goal in the Hub. The owner approved this spec in the Blendity Hub.
- **Requirements:** R-05, Q-07. This round supplies evidence for the separate two-core 144 FPS goal.
- **Decisions:** Existing renderer and measurement contracts apply. No architectural decision is required for a local triangle traversal change.
- **Implementation:** Implementer for the CPU raster path, independent test engineer and code reviewer, with the Hub owning the timing window.
- **PR:** [Task branch review targeting main](https://github.com/EmilianoManaloIV/blendity/pulls?q=is%3Apr%20head%3Atask%2F0666-two-core-performance-baseline).

## Goal

Reduce the CPU cost of interactive transparent scenes with two cores available. Retain exact transparency, depth and picking results.

## Scope

- In: Measure the CPU transparent pass on sparse, dense and heavily overdrawn generated scenes. If the evidence supports it, compute triangle bounds once and visit only intersected row bands while keeping the stable sorting order.
- Out: Quality reductions, approximate compositing, new dependencies, changes to material semantics, and changes to the user's frame limiter settings.

## Likely files

- `src/render/raster.cpp` in `Renderer3D::draw_see_through`.
- `tests/test_render.cpp` for reference color, depth and ID comparisons.
- `docs/perf/0666-two-core-transparency.md` for the constrained workloads and results, and `changelog.d/0666-two-core-performance-baseline.md`.

## Acceptance criteria

1. Use the same executable revision, scene, camera, output size and CPU viewport settings for each control pair. Verify two distinct cores, an 8 GiB cgroup ceiling and zero swap on the constrained Linux run. Record that the host CPU and headless presentation differ from a physical target device.
2. Record transparent-pass work, end-to-end frame work, p50, p95, p99, longest interval, every interval at or above 1000/144 ms, and peak memory. Use an uncapped real-loop configuration after applying quality settings when measuring desktop cadence. Record accepted presentation and frame work separately.
3. Preserve bitwise color, depth and picking planes with equal-depth transparent triangles, off-screen and near-clipped triangles, and mirrored or inside fog volumes. Preserve opaque and empty cases and reject the candidate if it introduces an unexplained slowdown or unbounded extra memory on heavy overlap.
4. Credit only the measured root cause in the pass inventory. Keep the broader 30% and over-144 FPS objective open until the full audit and representative low-end device evidence are available.

## Tests and checks to run

- Run local Windows release builds with and without the optional libraries, and the Ubuntu WSL release build. Run the render, GPU and editor groups, and the full hosted suite.
- Compare the reference and candidate in the same quiet timing window with generated input. Run the existing small geometry journey as a control. Record actual hardware cadence separately on a suitable physical device.

## Risks and edge cases

- A tall triangle may intersect every band. Keep peak scratch memory bounded and compare high-overdraw scenes.
- Stable depth ties, near-plane clipping and same-pixel blending are observable. Bounds must continue to use the original screen coordinates and rounding.
- The worker count, integer CPU mask, frame limiter and compositor can each distort a throughput comparison. Record them explicitly.

## Documentation to update

- Add the round fragment with a performance section, and record measurement scope, raw evidence paths and fidelity checks in the performance report. Preserve the existing renderer and task/ADR documentation conventions.

## Outcome

Source inspection on PR #516 identifies repeated screen-bound calculation and full sorted-list traversal in every eight-row band. The stock and dense baseline journeys are recorded below. Compare parity and timing before promoting any product change. [Transparency implementation](../../src/render/raster.cpp#L2460) · [Constrained runner](../../tools/dev/low_end_vm.py) · [Existing low-end report](../perf/0622-low-end-vm.md)

### Two-core headless baseline

The current #516 Linux build ran with affinity CPUs 0 and 2 on separate WSL core IDs, an 8 GiB enforced cgroup ceiling and zero swap. The viewport was CPU-rendered at 1280 × 720 on Low. The existing 64-cube journey peaked at 5.5 ms for a steady orbit frame.

| Generated grid | Steady orbit mean across three runs | Longest steady frame |
|---|---:|---:|
| 4,096 opaque triangles | 6.37–7.10 ms | 9.2 ms |
| 4,096 blended triangles | 9.22–9.66 ms | 11.3 ms |
| 16,384 opaque triangles | 7.27–7.40 ms | 9.1 ms |
| 16,384 blended triangles | 14.04–14.39 ms | 16.1 ms |

The opaque and blended variants had matching mesh counts. The timing gap includes compositing and other pipeline differences. Isolate the band scan before attributing a share of the gap to it. The stock journey reports aggregate drag timings. Per-frame deadline counts and presentation cadence are pending. [Stock profile](D:/Blendity-agent-scratch/0666/baseline-stock-user/result.json) · [Dense profile](D:/Blendity-agent-scratch/0666/baseline-dense/result.json) · [Quiet window](C:/blab/0666-verified-cgroup.log)

The final candidate cut the 16,384-triangle blended frame p95 from 14.93–16.92 ms to 11.17–13.58 ms in the matched two-core window. It preserved exact color, depth and picking in the focused fixed-input comparisons. The heavy-overlap fallback kept typical pass timings within the stock range. See the [matched timings and raw evidence index](../perf/0666-two-core-transparency.md). Physical device cadence remains unmeasured.
