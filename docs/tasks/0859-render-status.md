# 0859: Lighting and render result identity

- **Status:** in review
- **Authorization:** owner-approved studio plan via Hub, Lighting, Render and Profiler
- **Requirements:** [R-05 and R-10 through R-12](../requirements.md)
- **Decisions:** [ADR 0106](../decisions/0106-renders-and-bakes-on-workers.md), ADR 0140, 0123 and 0134
- **Implementation:** implementer in isolated studio checkout at d2931eb9
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Identify the active camera, output and progress. Keep the most recent valid result identifiable when the next operation stops or becomes obsolete.

## Scope
- In scope are render and lighting status, CPU and GPU attribution in Profiler, and late bake completion handling.
- Exclude new rendering algorithms, device selection changes and new file formats.

## Likely files
- [Editor state](../../src/editor/editor.h), [panels](../../src/editor/panels.cpp), [render worker](../../src/editor/render_view.cpp) and [bake completion](../../src/editor/lighting.cpp)
- [Editor tests](../../tests/test_editor.cpp)

## Acceptance criteria
1. Distinguish the active camera and intended output from a prior result. Describe progress according to the operation.
2. A discarded or superseded bake cannot overwrite current data or timings.
3. Report CPU and GPU work separately using observed counters where available.

## Tests and checks to run
- Hub runs BLENDITY_TEST_FILTER=0859, editor and relevant GPU checks on supported hosts, then CI per ADR 0134.
- Editor stress for UI regressions. No geometry changes.

## Risks and edge cases
- Late worker completion, GPU upload delay, preview versus final rendering, changed camera selection, no result, offline CPU-only builds and incomplete work.

## Documentation to update
- changelog.d/0859-render-status.md with README and usability notes.

## Reading results
- In Render, Next camera uses the same [camera selection](../../src/editor/scene_view.cpp) as rendering, including a camera sequence override. With no enabled camera it uses Scene view. Full render includes the resolution percentage and camera aspect. Save suggests Renders/ and lets you choose a destination.
- Running and Last completed identify the captured dimensions and camera. Last completed records the identity and device of the last successful image in this session. It does not keep a second image. Save uses the displayed picture, including a partial one after Stop. During initial rendering Save waits for pixels. [Render workers](../../src/editor/render_view.cpp) use their own sample target and [MoonRay](../../src/editor/moonray_ui.cpp) reports its own progress. CPU rasterization has no sample fraction.
- Lighting shows the scene's output directory, lightmap count and probe volume count. Cancelling retains the current lightmaps. Standalone Light Volumes and Reflection Probes already finished may apply on ordinary cancellation per round 412. If Generate Lighting starts a replacement before that cancelled job lands, [bake_start](../../src/editor/lighting.cpp) now discards its entire pending snapshot. Clear and a different scene continue to discard it. Cancel after staging also cleans the temporary bake directory.
- In Profiler, Worker elapsed includes waits and saving. Apply is the editor-thread interval. The CPU and GPU figures are counts of lightmap texels processed by each path, using the [lightmapper counters](../../src/render/lightmapper.cpp). They exclude other bake phases and do not estimate device times. [The tray](../../src/editor/job_tray.cpp) shows saving, upload and application as phases of one bake.

## Outcome
Four editor cases under RenderStatusTests cover a real raster preview and renamed camera, an injected traced preview with changed settings and zero-sample Stop, a real CPU bake with injected late probe results and staging directory, and synthetic CPU/GPU counter splits. Actual hardware timings, MoonRay and screen pixels are outside this fixture. The Hub owns runtime verification, independent review and publication. Local static checks passed for the fragment and both HCI audits.
