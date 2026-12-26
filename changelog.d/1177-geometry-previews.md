## 2026-12-25 (round 1177): Per-object geometry previews

**Asked:** Let artists see a simplified mesh, keep the last accurate mesh visible, or see full geometry during the edit.

**Changed (task 1177, ADRs 0055 and 0123)**

- Added a per-object delivery policy and a worker-side mesh proxy that clusters vertices and retains UVs and material indices on surviving faces. The release uses the exact evaluated mesh for every mode.

**Checked:** The focused transport suite passed 264 checks across four rounds. Joined sender and receiver verification is pending.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets
Live Link offers Simplified, Last Accurate and Full geometry modes during object edits.

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `transport::mesh_delivery`, `transport::simplify_mesh` (`editor/artist126/transport/a126_transport_geometry.*`) | Edit-phase geometry policy and display mesh generation | Live Link sender | task 1177 |
