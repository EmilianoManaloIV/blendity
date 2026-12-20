# 0874: Probe controls and planar reflections

- **Status:** in review
- **Authorization:** owner-approved Studio matrix 42-46 via Hub, b515c74b
- **Requirements:** R-05, R-10
- **Decisions:** ADR 0197 and ADR 0134
- **Implementation:** assigned worker
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Create and inspect room probes and real-time planar reflectors with predictable cost and safe fallback.

## Scope
- Include probe creation, influence bounds and capture, targeted refresh and stale status, visible planar views, Undo and serialization.
- Preserve existing baked probes and Live Link support. No new external renderer integration.

## Likely files
- src/scene/scene.h and scene.cpp, src/editor/render_view.cpp, panels.cpp, world_kit.cpp and light_volume_bake_ui.cpp, src/render/raster.cpp and relevant tests.
- tests/test_gpu.cpp for the deferred Scene viewport device transition.

## Acceptance criteria
1. Directly create, select, inspect, refresh, save and reload. Check Undo/Redo and movement. Probe status is tied to actual stored lighting.
2. Bound planar work by resolution and count. Clip behind the plane, exclude its surface and avoid recursive captures. Verify camera and reflected subject motion, floor, mirror, offscreen and facing planes in Scene and Game.
3. Reject a standalone capture when a realtime light or a lit surface map changes before landing. Keep the previous cube and the normal lightmap key.
4. Preserve requested options on unsupported paths. Existing probe-only, disabled and mixed paths remain measurable and separate.
5. On Vulkan hardware, request GPU drawing once. Verify a shaded Scene uses the card before enabling a visible planar floor, switches to CPU drawing with one nonempty capture at the selected quality, then resumes card drawing when disabled. Check the requested device throughout. Record an unavailable card as skipped.

## Tests and checks to run
- Hub runs filter 0874, lighting, render, editor, Live Link groups and stress. Record capture counts, peak memory and timings per quality with disabled, probe, planar and mixed configurations where available. Compare adjacent rooms and rough/polished objects.
- In the GPU slot run `BLENDITY_TEST_FILTER=0874` with `--group gpu`. Require a named device and three transitions reported as GPU, CPU and GPU. A skip leaves the hardware check pending. Read the Scene backend directly because planar views bypass the generic refusal counter. This fixture does not test final path tracing or Live Link.

## Risks and edge cases
- A reflected view flips handedness. Degenerate scales, grazing views, overlap, hidden meshes, unsupported devices and stale data must fall back safely.

## Documentation to update
- ADR 0197, lighting guidance and changelog.d/0874-reflections.md.

## Outcome
Independent static review approved through test blob d7c9cdd4. Follow-up review found that standalone captures use real-time lights and lit materials omitted from the lightmap key. The probe-only comparison now includes these fields, texture generation and splat placements. New cases change the sun and the floor map before landing. Follow-up review and execution pending. See the [guide](../guides/lighting.md#reflections) and [ADR](../decisions/0197-reflections.md).

- [Creation](../../src/editor/editor.cpp), [settings](../../src/scene/scene.cpp) and the [Inspector](../../src/editor/panels.cpp) support both objects. [Probe storage](../../src/render/reflection_probe.cpp) retains the original cube prefix with an optional checksummed pose table. [Refresh](../../src/editor/light_volume_bake_ui.cpp) and [landing](../../src/editor/lighting.cpp) guard current ownership and capture inputs. The status check does not detect arbitrary room changes. Existing [Live Link](../../src/editor/livelink.cpp) settings remain separate.
- [Deferred views](../../src/editor/render_view.cpp) use per-camera visible IDs, a mirrored camera and an oblique near plane. The capture bypasses planar rendering. An eligible but fully occluded object can still select CPU drawing. Measure that case separately.
- Four [fixtures](../../tests/test_lighting.cpp) under 0874 reflection cover object history and reload, targeted capture and stale rejection, adjacent rough and polished samples, and independent moving views. The last prints capture count, edge, pixels, peak target bytes and capture/draw time. Peak target bytes exclude main HDR, renderer scratch and other process memory.
- See the hardware check below. Animated character motion and Live Link need separate checks. Water coverage is an opaque, reduced-strength floor only.

### Hardware check

On Windows at 44891412, the RTX 4070 SUPER passed the 13-check reflection probe invalidation case and the 13-check planar fallback case. The Scene started on Vulkan, switched to CPU with one 96-pixel planar capture and returned to Vulkan after disabling the floor. The requested GPU device stayed selected through all three settled states.

The Hub set BLENDITY_VIEWPORT_DEVICE to cpu and gpu in separate runs. The planar captures use the CPU in both. The two-view lighting case passed 34 assertions with CPU requested and another 34 with GPU requested. At tier 2 the Scene and Game captures reached a 384-pixel edge and the reported peak target size was 2,752,512 bytes. The highest process working sets observed by polling were 79,093,760 bytes with CPU requested and 477,741,056 bytes with GPU requested. The separate probe run reached 1,922,015,232 bytes and the fallback run reached 361,304,064 bytes. These are host memory observations from functional checks during other work. They do not isolate graphics memory or establish timing improvements.
