# 0895: first use and recovery

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-05, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** GPU owner with independent verification
- **PR:** pending Hub integration

## Goal
Profile Vulkan discovery, OptiX enumeration, cache setup, docking and pipeline creation in gpu_device.cpp and gpu_views.cpp. Compare opening Render first versus requesting the device list first. Share one readiness result with the UI.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/render/gpu_device.cpp`
- `src/editor/gpu_views.cpp`
- `src/editor/editor_commands.cpp`
- Hub reservations include `src/render/gpu_device.h`, `src/render/optix_device.cpp`, `src/editor/editor.h`, the Render Devices block of `src/editor/panels.cpp` and `tests/test_gpu.cpp`.

## Acceptance criteria
1. Target ≤100 ms blocking and ≤50 ms for first feedback. Verify cold, warm, invalid-cache and CPU fallback paths. Preserve requested device, prevent duplicate setup and handle closing during initialization.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0895 cases, then gpu,render and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0895-devices.md` and this task outcome.

## Outcome
Source review at 4d3079ba found that prewarm and viewport opening called available() before dispatch, Render called devices() from layout, and gpu list enumerated on the calling thread. The old tried flag preceded loader setup and vector writes. A concurrent caller could see an incomplete table. Vulkan now publishes one process-wide result including failure. Render polls it and shows progress, and interactive gpu list reports from a worker. The OptiX status and capability checks share names and the enumeration diagnostic. Headless requests remain synchronous. View workers return the raster, error and elapsed time together without writing editor state. A rejected pipeline cache no longer counts as used.

Repeated interactive list commands only print progress when they acquire the listing flag. This prevents a duplicate request from leaving a progress line after the worker's final report. Switching GPU to CPU and back while opening keeps the pending attempt. If it fails, the viewport shows that error until the next explicit selection.

### Verification handoff

- Run the gpu group with `BLENDITY_TEST_FILTER=0895` in a fresh process, then the full groups above. Include the existing corrupt pipeline cache and OptiX disable checks. A reduced build must return a completed empty inventory.
- With 0881 and scratch project, trash and cache paths, compare separate interactive launches with CPU viewport and CPU render defaults to isolate enumeration. Run `window Render`, wait for its first painted frame, then `gpu list`. Reverse the order in a new process. Repeat with GPU defaults and a render to exercise prewarm and pipeline creation. Use `BLENDITY_GPU_PROFILE=1` for diagnostic runs to log dock command duration, Vulkan and OptiX enumeration, compute cache setup and pipeline creation separately. Measure input to first feedback and worst blocked frame externally. Dock command time excludes painting. Use uninstrumented paired runs for acceptance.
- Repeat with empty, retained and truncated scratch caches, absent hardware and disabled OptiX. Compare requested device, available cards, fallback reason and rendered pixels. Repeat the list while pending, change viewport, close and reopen Render, change projects and exit mid-open. The viewport future can still wait at shutdown. Explicit renders that require the final list may still wait for discovery.
- Repeat `gpu list` through completion and check that the last report ends with OptiX status. Switch GPU to CPU and back during a failing viewport open. Check the fallback reason persists across frames and only another selection retries.
- No builds, application tests, stress, hardware probes, latency measurements or independent review performed by the implementer. Hub verification pending. No gain claimed.

Independent review passed after correcting duplicate progress and pending viewport retry. Explicit render and shutdown may still wait for discovery. Joined runtime checks remain pending.
