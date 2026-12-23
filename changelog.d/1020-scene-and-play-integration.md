## 2026-12-22 (round 1020): Scene and Play volume groups

**Asked** Keep volume definitions across scene edits and run grouped contacts in Play.

**Changed (task 1020, ADRs 0196 and 0204)**
- Clone authored groups and profiles, remap duplicated owners and keep Play effects out of scene snapshots.
- Combine analytic actor origins, camera and listener points with available Jolt trigger pairs. Expose transient weights, events, camera frames and local action bindings.

**Checks** Cover a two-box crossing, owner removal, restart and preview isolation. Joined Play verification belongs to the integration pass.
