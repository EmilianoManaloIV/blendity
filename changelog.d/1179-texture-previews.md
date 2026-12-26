## 2026-12-25 (round 1179): Progressive texture delivery

**Asked:** Show a small texture preview while the selected-quality map transfers.

**Changed (task 1179, ADRs 0055 and 0123)**

- Encode a reduced map on the worker, then queue it ahead of its same-revision, selected-quality result when the preview is smaller. The completed asset remains the source for saves.

**Checked:** The focused transport suite passed 264 checks across four rounds. Joined sender and receiver verification is pending.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets
Live Link can display a lightweight texture before the selected-quality map arrives.

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `transport::texture_preview`, `transport::queue_texture` (`editor/artist126/transport/a126_transport_texture.*`) | Reduced texture worker input and preview/final queue pairing | Live Link maps | task 1179 |
