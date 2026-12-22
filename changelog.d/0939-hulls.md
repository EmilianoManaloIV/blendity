## 2026-12-21 (round 939): Convex pieces preserve collider openings

**Asked:** Split concave solids without sealing known cavities.

**Changed (task 0939, ADR 0196)**
- Split closed triangle surfaces along face planes. Reject fits that exceed the part budget, change volume beyond tolerance or cover a protected point.

**Checked:** Four isolated geometry cases passed against the 0932 validator. Joined platform suites and stress remain pending.

<!-- ARCHITECTURE -->
The convex fitter in scene/ac123/hulls.cpp clips oriented faces into a binary space partition. Each solid leaf becomes an outward triangle hull in owner coordinates. The caller assigns identifiers and rechecks protected volumes after padding.
