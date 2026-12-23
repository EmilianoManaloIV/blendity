## 2026-12-23 (round 1098): Local Unity room adapters

**Asked** Let designers choose what overlapping rooms control in a saved Unity scene.

**Added** After Persist Volume Groups, open the group component menu and choose Prepare Local Volume Adapters. Assign the group listener or camera, choose local AudioSource levels or rendering Volume weights, then enable the matching entries. Each entry pins the received profile including its serialized fields. Delete a stale entry and prepare again to review changed settings. Avoid binding a target twice. Project code can poll water, weather, damage, navigation and streaming winners and request a dedicated local additive scene.

**Checked** Unity metadata checked. Standalone reopen, contact, rendering and stress runs remain with Hub integration.

<!-- README -->
after: Unity Live Link receives static Auto Collider parts with triggers, physics materials and layer masks.
Prepare Local Volume Adapters pins Unity room effects to local targets and lets game code query the winning room (round 1098).

<!-- docs/ARCHITECTURE.md -->
after: | `bridges/unreal/.../BlendityLinkProtocol.cpp`
| `VolumeAdapters` | Unity player profile matching and room selection | Local bindings, VG1, shared audio and rendering weights, dedicated additive scene leases | task 1098 |
