## 2026-12-25 (round 1175): Active mesh transfer priority

**Asked:** Give the active mesh priority over background texture transfers and isolate each receiver.

**Changed (task 1175, ADRs 0055 and 0123)**

- Added per-session queue state with byte, entry and revision-key limits. Revisions supersede older queued data for the same stream. Each receiver advances its own bounded chunks.
- Track transient display data separately from completed assets when applying decoded transfers.

**Checked:** The focused transport suite passed 292 checks across four rounds, including cancellation during an interrupted accurate transfer. Joined sender and receiver verification is pending.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets
Live Link can prioritize the active mesh between background map chunks for each negotiated receiver.

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `transport::Queue`, `transport::Replica` (`editor/artist126/transport/a126_transport_queue.*`) | Bounded receiver-local transfer scheduling and separate preview and completed asset state | Live Link sender and displays | task 1175 |
