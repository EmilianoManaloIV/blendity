## 2026-12-25 (round 1314): Verify Unreal scene baking before offline reopen

**Asked:** Exercise the production scene bake after the missing texture and stair deletion trial.

**Added (task 1314)**
- The opt-in Unreal probe checks baked owners, mesh and material bindings, saved texture packages and cleanup before reopening the level in a disconnected editor.

**Checked:** All 30 Unreal and 14 shared offline controls passed. Native verification remains with the Hub. No product stress workload.

<!-- tools/README.md -->
append:
Use the [Unreal scene bake trial](artist126/hub/room_unreal/README.md) with the 1313 receiver to check saved packages and offline owner identities (round 1314).
