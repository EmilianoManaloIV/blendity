## 2026-12-22 (round 1074): Bounded Live Link transfers

**Asked:** Keep interactive changes moving during large transfers and resume matching staged data.

**Changed (task 1074, ADR 0055)**
- Added per-peer staging, optional run-length compression, resumable chunks and complete-payload checks for negotiated transfers.
- Enforced the server queue limit when replacing a pending message and retired drained coalescing keys.

**Checked:** CPU reference vectors for interruptions at 10%, 50% and 99%. Native group ll125_1074, editor stress and joined receiver checks pending Hub slots.

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `ll125::TransferQueue` (`editor/ll125/ll125_transport.cpp`) | Stage bounded payloads per peer, pump one chunk into an idle queue, resume a verified identity from a retained prefix and deliver only after CRC32 validation | - | task 1074 |
