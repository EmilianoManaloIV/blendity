## 2026-12-22 (round 1041): Live Link volume groups

**Asked:** Send group membership once a bridge has the matching collider snapshots.

**Added (task 1041, ADR 0203)**
- Bridges that offer vg1 receive owner-local boxes and convex regions, trigger references and effective profile requests. Unavailable groups retire independently and return when their references resolve.
- Live Link shows participating peers, pending groups and queued sets. Receiver application remains unverified.

**Checked:** The sender tests cover mixed capabilities, replacement, retirement, reconnect and chunked groups. Joined editor and bridge runs are tracked by the Hub.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets
Live Link queues volume groups for compatible bridges after their collider updates and shows pending groups (round 1041).

<!-- docs/ARCHITECTURE.md -->
after: | `ColliderSender` and `collider_snapshot`
| `VolumeSender`, `Link::Impl::send_groups` | Per-peer volume membership, effective profiles and retirement after collider snapshots | Live Link | task 1041 |
