## 2026-12-22 (round 1063): Live Link session and capability contract

**Asked:** Keep existing clients working when a newer peer offers extra features.

**Changed (task 1063, ADR 0211)**
- Added a bounded hello reader, readiness and exact feature checks with fallback reasons, and per-peer scene and session matching for Live Link adapters.

**Checked:** CPU fixtures cover legacy and extended offers, rejected input and reconnect. Joined native tests and responsiveness measurements await Hub verification.

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382` (`tests/test_livelink.cpp`)
| `parse_offer`, `check`, `matches` (`scene/ll125/ll125_protocol.cpp`) | Live Link feature versions, readiness and session scope | ADR 0211 | task 1063 |
