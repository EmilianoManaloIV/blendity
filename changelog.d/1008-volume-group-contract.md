## 2026-12-23 (round 1008): Shared Volume Group records

**Asked:** Let separately named groups use the same room or trigger without copying collision geometry.

**Added (task 1008, ADR 0208)**
- Scene-local member and group IDs survive label and list changes. Missing links remain available for repair.
- Explicit trigger references, owner-local boxes and convex points share one membership model. Groups reference profiles by key and filter cameras, listeners and actors independently.

**Checked:** All 87 checks in eight focused Windows model tests passed. Joined persistence and editor checks belong to the integration pass.

<!-- docs/ARCHITECTURE.md -->
append:
The scene stores Volume Groups as independent group and member lists (ADR 0208). Group references use stable member IDs and decimal profile IDs. Resolve source revisions and geometry before use. The records never create collision components.
