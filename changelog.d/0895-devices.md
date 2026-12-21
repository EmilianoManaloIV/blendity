## 2026-12-20 (round 895): Checking GPU devices in the background

**Asked:** Keep the editor responsive when opening Render or listing devices for the first time.

**Changed (task 0895)**
- Render displays progress while checking cards. The interactive `gpu list` command reports the results in the console when ready. Both share Vulkan discovery with viewport and renderer startup.
- Viewport opening returns its result to the editor thread. OptiX diagnostics reuse the card inventory, and pipeline statistics exclude caches the driver rejected.

**Checked:** Added a concurrent device discovery test. See task 0895 for pending build, hardware, fallback and latency checks.

<!-- docs/ARCHITECTURE.md -->
after: | `render/gpu_device.cpp` | Loads
| `gpu::devices_async()`, `gpu::log_devices()` | Render polls one Vulkan inventory. The interactive device list waits for it on a worker and reports OptiX diagnostics from the same CUDA inventory used by the renderer (task 0895). | GPU device discovery |
