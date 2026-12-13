## 2026-12-02 (round 657): Faster blend-shape lookup while posing dense rigs

**Asked:** Keep IK and FK posing responsive on a dense humanoid with physics running.

**Changed (task 0657)**

- Hash and apply blend shapes with a per-call index when a renderer has many weights. Keep the mesh's shape order, the first weight for a repeated name, and the same authored and view-dependent weight sum.
- Keep direct lookup for short lists and use the current weights for each evaluation, including during animation and mesh edits.

**Checked:** The scratch candidate and original produced identical geometry at three checkpoints with 40 keys. In two alternating physics-enabled SideRail pairs, average editor work fell from 14.32 to 12.28 ms for IK and from 14.62 to 13.00 ms for FK. Slow frames remain. The production build passed 13,182 checks on Windows and 13,090 on Linux, and the Linux quick posing stress section completed.

<!-- docs/PERFORMANCE.md -->
append:
## Round 657: blend-shape lookup during posing

Shinano inside SideRail ran 57 spring chains during every movement of the matched IK and FK drags. The indexed scratch build saved about 1.6–2.0 ms of mean editor work per movement. Some editor intervals still exceeded 16.67 ms. See [task 0657](tasks/0657-ik-fk-frame-budget.md) for the fixture, two alternating comparisons per gesture and their limits.
