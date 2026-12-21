# Blendity 1.2.2 integration index

The owner approved the [performance and stability brief](https://chatgpt.com/space/page_eaf3e7e3a6d88191b1a68f5caee03cee) and [32 tasks](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2). The provisional base is [1f28e7e1](https://github.com/EmilianoManaloIV/blendity/pull/548), including #547 and 408c3976. Recheck against the final 1.2.1 revision before release. Do not count existing failures, skipped paths or unmatched measurements as passes.

## Dispatch and dependencies

Each row assigns one writer. Read-only analysis and independent fixtures may start immediately. The last column gates integration. A producer hands each consumer the exact revision, command, input hashes, result and limitations. Record changes to shared paths here before editing. The Hub owns common headers, shared test files and stress registration until a single writer takes a reservation.

| Task | Owner | Primary paths | Checks | Inputs |
| --- | --- | --- | --- | --- |
| [0880](../tasks/0880-hub.md) | Hub | `docs/perf/0880-index.md` | Hub | base |
| [0881](../tasks/0881-measure.md) | Measurement | `tools/bench_studio.py`, `tools/studio_pairs.py`, `tools/test_studio_pairs.py` | tooling | 0880 |
| [0882](../tasks/0882-coverage.md) | Reliability | `tools/studio_stress.py`, `tools/studio_inventory.py`, `tools/test_studio_stress.py` | tooling | 0880 |
| [0883](../tasks/0883-open.md) | Startup | `src/editor/project_home.cpp`, `src/scene/scene_io.cpp` | editor | 0881 |
| [0884](../tasks/0884-selection.md) | Editor | `src/editor/editor.cpp` | editor | 0881 |
| [0885](../tasks/0885-panels.md) | Interface | `src/editor/panels.cpp`, `src/editor/project_window.cpp`, `src/editor/ui.cpp` | hci,editor | 0881 |
| [0886](../tasks/0886-edit.md) | Modeling | `src/editor/scene_view.cpp`, `src/editor/scene_pick.cpp` | modeling,editor | 0881 |
| [0887](../tasks/0887-tools.md) | Modeling | `src/scene/mesh_tools.cpp` | modeling | 0881 |
| [0888](../tasks/0888-geometry.md) | Geometry | `src/editor/draw_tool.cpp`, `src/scene/mesh_tools4.cpp` | modeling | 0882 |
| [0889](../tasks/0889-blockout.md) | Architecture | `src/scene/blockout_field.cpp`, `src/scene/blockout_mesh.cpp` | blockout | 0882 |
| [0890](../tasks/0890-deform.md) | Modifiers | `src/scene/mesh_deform.cpp`, `src/scene/modifiers.cpp` | modeling | 0881 |
| [0891](../tasks/0891-sculpt.md) | Sculpt | `src/editor/sculpt.cpp` | sculpt | 0881 |
| [0892](../tasks/0892-paint.md) | Paint and sketch | `src/editor/paint.cpp`, `src/texture/paint_layer.cpp`, `src/editor/sketch_tool.cpp` | sketch,editor | 0882 |
| [0893](../tasks/0893-uv.md) | UV | `src/scene/uv.cpp`, `src/scene/uv_parts.cpp`, `src/editor/uv_editor.cpp` | modeling | 0882 |
| [0894](../tasks/0894-visibility.md) | Scene scale | `src/editor/scene_splats.cpp`, `src/render/raster.cpp` | render | 0881 |
| [0895](../tasks/0895-devices.md) | GPU | `src/render/gpu_device.cpp`, `src/render/gpu_device.h`, `src/editor/gpu_views.cpp`, `src/editor/editor_commands.cpp`, `tests/test_gpu.cpp` | gpu,render | 0881 |
| [0896](../tasks/0896-materials.md) | Shading | `src/render/shading.cpp`, `src/texture/procedural_texture.cpp` | render | 0881 |
| [0897](../tasks/0897-effects.md) | Viewport | `src/render/camera_filter.cpp` | render | 0881 |
| [0898](../tasks/0898-bake.md) | Lighting | `src/render/lightmapper.cpp` | lighting | 0881 |
| [0899](../tasks/0899-preview.md) | Lighting | `src/editor/lighting.cpp`, `src/editor/render_view.cpp`, `src/render/pathtracer.cpp` | lighting,render | 0881 |
| [0900](../tasks/0900-motion.md) | Animation | `src/scene/sequence.cpp`, `src/scene/animation.cpp`, `src/editor/seq_audio.cpp` | animation | 0881 |
| [0901](../tasks/0901-physics.md) | Physics | `src/scene/physics_jolt.cpp`, `src/scene/colliders.cpp` | physics | 0881 |
| [0902](../tasks/0902-assets.md) | Assets | `src/scene/import.cpp`, `src/scene/export.cpp`, `src/scene/import_splat.cpp` | assets | 0881 |
| [0903](../tasks/0903-recovery.md) | Projects | `src/core/project_files.cpp`, `src/core/project_git_status.cpp` | editor | 0883 |
| [0904](../tasks/0904-sync.md) | Live Link and collaboration | `src/editor/livelink.cpp`, `src/core/collab_projection.cpp` | livelink,collaboration | 0902 |
| [0905](../tasks/0905-jobs.md) | Jobs | `src/core/jobs.cpp` | editor | 0881,0883,0898 |
| [0906](../tasks/0906-cache.md) | Memory | `src/image/image.cpp` | assets,render | 0881,0898,0902 |
| [0907](../tasks/0907-diagnostics.md) | Diagnostics | `tools/perf_suite.py` | tooling | 0881,0882 |
| [0908](../tasks/0908-joined.md) | Integration | `tools/verify_joined_122.py` | integration | 0883–0907 |
| [0909](../tasks/0909-soak.md) | Verification | `tools/soak_122.py` | integration | 0908 |
| [0910](../tasks/0910-manual.md) | Documentation | `docs/perf/0910-results.md`, `tools/check_rollback_122.py` | Hub | 0908,0909 |
| [0911](../tasks/0911-release.md) | Hub | `docs/handoff/README.md` | Hub | 0909,0910 |

## Verification

Use the [previous survey](0872-studio.md) for triage and [output controls](0872-supplement.md) for parity. Reproduce with the same work, hardware, flags and thread count. Separate first use and steady state. Report typical, p95 and maximum latency, peak and retained memory, CPU and actual device. Bracket AB and BA pairs with same-build controls. Accept a gain only if it repeats outside the control spread and the output remains correct. Preserve unsuccessful trials. A verified no-change decision is a valid outcome.

Use separate scratch projects and trash. The Hub grants two Windows compile slots, one WSL slot, exclusive GPU and high-memory runs, and quiet timing windows. Keep all safeguards enabled and stop flagged actions. Keep hair and Mac reviews paused. Require separate tests and review, then a joined rerun. Publish to a draft stack for the owner to merge. No release action follows automatically.
Additional reservations for 0895 include src/editor/editor.h (device future), src/editor/panels.cpp (Render Devices block only, before 0885) and src/render/optix_device.cpp (enumeration). Task 0886 owns tests/test_editor.cpp until handoff.

## Additional owner-approved face editing

The Hub integrates [Offset Face](../tasks/0912-offset.md), [Select Surface](../tasks/0913-surface.md) and [Delete and Heal](../tasks/0914-heal.md) in scene_view.cpp following 0886. Each worker owns its own face operation files. The Hub coordinates shared modeling tests. Include all three in 0908 through 0911.
