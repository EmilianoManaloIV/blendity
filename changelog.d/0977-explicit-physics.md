## 2026-12-22 (round 0977): Require collision components in Play

**Asked:** Let a Rigidbody move without giving every visible mesh a collision shape.

**Changed (task 0977, ADR 0204)**
- Only enabled collision components participate in Play. Disabling or removing a collider releases the body. Invalid or stale generated parts no longer turn into triangle collision.
- The dependency-free simulator approximates explicit primitives and valid legacy static parts. Advanced compounds, including sensors, still require Jolt.

**Checked:** Added motion, contact, removal and stale geometry tests for both physics paths. Integrated runs pending.
