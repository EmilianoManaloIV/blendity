## 2026-12-26 (round 1403): Unity capture and lightmap ownership

**Asked:** Preserve capture and lightmap behavior when updating Unity Live Link.

**Fixed (task 1403, ADR 0183, 0213)**
- Capture checks use the receiver’s material snapshot to detect texture changes.
- The atlas test covers paired ownership and deferred replacement alongside legacy delivery.
