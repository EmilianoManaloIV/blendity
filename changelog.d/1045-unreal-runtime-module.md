## 2026-12-23 (round 1045): Baked Unreal volume groups

**Asked:** Keep selected trigger regions and gameplay hooks available in a cooked map after disconnecting Live Link.

**Added (task 1045, ADR 0204)**
- The BlendityVolumes runtime module builds query-only boxes, spheres, capsules and convex proxies from saved members. It combines overlaps per actor after physics and exposes Blueprint visits, camera post-process weights and local audio listener weights. A matching local purpose, version and key enables delivery.

**Checked:** 62 focused portable visit, trigger and weight checks passed. Unreal build, PIE, packaging and stress checks await coordinated verification.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Unreal can keep baked volume groups in a map and deliver visits and weights to locally bound Blueprint handlers (round 1045).
