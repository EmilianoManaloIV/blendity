## 2026-12-21 (round 0940): Protect through openings in segmented walls

**Asked:** Preserve passage space and user exclusions during collider fitting.

**Changed (task 0940, ADR 0196)**
- Detect straight passages through aligned wall segments, including stepped arches, raised windows and rotated tunnels. A back panel closes a recess.
- Check proposed parts against openings and explicit exclusions. Reject incomplete or imprecise maps.

**Checked:** A Python projection model matched a cell oracle on 1,000 generated layouts. Native acceptance and joined fitting checks await Hub verification.
