## 2026-12-12 (round 734): Connect approved project peers

**Asked:** Exchange bounded reliable messages directly on a LAN and over the internet.

**Changed (task 0734, ADR 0167)**

- Added optional libdatachannel transport with authenticated offer and answer digests, ordered binary messages, LAN discovery and direct invitation delivery, configurable ICE servers and TURN relay policy. The optional SDK can be packaged alongside the application. Builds without it report the feature unavailable.

**Checked:** Two peers exchanged binary messages in both directions on Windows and Linux. Linux also exercised a local coturn relay. Tampered offers, incorrect answer approvals, duplicate approvals and oversized sends were rejected. Discovery returned the guest and host addresses without admitting either peer.

<!-- docs/ARCHITECTURE.md -->
after: | `net::get`, `download`, `sha256`
| `collab::PeerTransport`, `LanSignaling` (`core/collab_transport.cpp`) | Admitted one-to-one WebRTC associations, bounded binary messages and IPv4 discovery. Both peers verify session digests through an authenticated channel. | libdatachannel v0.25.0 (task 0734, ADR 0167) |
