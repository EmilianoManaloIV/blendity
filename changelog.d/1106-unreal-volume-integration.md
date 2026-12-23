## 2026-12-22 (round 1106): Local Unreal volume handlers

**Asked:** Extend explicitly baked volumes while keeping previews inert.

**Changed (task 1106, ADR 0209)**
- After inspecting a baked effect, call Pin Effect from a local editor utility and save the level. The first pin switches that group to exact approvals. Pin each wanted profile. Changed fields require unpinning and approving again.
- Bind On Audio to a listener, On Post Process, On Weather (environment) and On Water to a camera, and On Streaming and On Navigation to actors. The local Blueprint chooses assets, mixes priorities and releases its contribution at zero weight. Call Set Cell Loaded with false before unloading the last reference and true when dependencies are ready.

**Checked:** Four source contract checks. Unreal automation, cook, restart and stress await joined verification.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets with per-owner channel and trigger settings (round 964).
  Pin approved profiles on baked Unreal volume groups to route weighted Blueprint events and suspend queries when a cell unloads (round 1106).

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| `ABlendityVolumeGroup::PinEffect`, `SetCellLoaded` (BlendityVolumes) | Local approvals compare the saved VG1 profile including encoded fields. Cell retirement cancels visits and releases weights. | Unreal runtime actor | task 1106 |
