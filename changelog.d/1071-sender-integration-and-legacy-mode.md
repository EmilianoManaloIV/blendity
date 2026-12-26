## 2026-12-22 (round 1071): Mixed Live Link sessions

**Asked:** Keep mixed bridge versions connected independently when one reconnects.

**Changed (task 1071, ADR 0211)**
- Added per-connection capability checks, bounded transfer queues and targeted light updates. Existing clients keep the scene stream. A late lightmap subscriber receives pages without refreshing other clients.
- Added material updates and per-receiver application receipts. With saved scene identity enabled, users can review incoming transform proposals, apply selected rows and undo the batch.
- Send the extra sky preview only to receivers that advertise environment support. Other clients continue to receive the existing world settings.

**Checked:** Added mixed socket and reconnect cases. Joined runtime, sustained slow-reader and editor timing checks await Hub slots.

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382` (`tests/test_livelink.cpp`)
| `Sessions` (`editor/ll125/ll125_session.cpp`), `Link::tick` | Live Link session negotiation, feature dispatch and targeted transfer queues | ADR 0211 | task 1071 |
