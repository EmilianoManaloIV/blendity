## 2026-12-20 (round 874): Room probes and planar reflections

**Asked:** Refresh a room without rebaking all lighting and preview moving objects in flat mirrors.

**Changed (task 0874)**
- Create a Reflection Probe from Light, inspect all six stored faces and refresh just that probe.
- Keep the previous capture if a real-time light or surface map changes during refresh.
- Create a Planar Reflection for an opaque mirror or floor. Deferred Scene and Game views each update up to two visible surfaces at the chosen quality.

**Checked:** Four lighting fixtures cover editing, persistence, probe selection and view-dependent captures. A separate Vulkan check covers CPU drawing for a visible mirror and the return to GPU drawing when disabled. See task 0874 for execution status.

<!-- README -->
after:   On two-core systems, heavy automatic overlap checks after large edits wait briefly for the geometry to settle (round 669).
  [Set up room probes and mirrors](docs/guides/lighting.md#reflections) and check the cost in each view.

<!-- docs/USABILITY.md -->
after: | Four colour signals for two tab states
| Inspecting one room probe required a wider lighting workflow. | Inspect its six faces and use Refresh This Probe to update just that capture (task 0874). |
