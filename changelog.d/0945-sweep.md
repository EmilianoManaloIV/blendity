## 2026-12-21 (round 945): Avatar clearance along routes

**Asked:** Identify the first obstruction along a proposed player path.

**Changed (task 0945)**
- Added geometric capsule checks along continuous route segments. Results distinguish physical penetration from insufficient safety margin and list trigger contacts separately.

**Checked:** Added tests for fitted openings, narrow turns, overhead beams, movement limits and malformed queries. Native verification remains with the Hub.

<!-- docs/ARCHITECTURE.md -->
after: | `collider_message`, `lod_message`
| `ac123::sweep_route` (`scene/ac123/sweep.*`) | Upright capsule clearance along world routes with explicit lifts and drops | Convex shapes and fitted obstacles from 0932 | task 0945 |
