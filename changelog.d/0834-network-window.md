## 2026-12-19 (round 834): A Network window for nearby collaborators

**Asked:** Give people on the same network a directly accessible collaboration window.

**Changed (task 0834, ADR 0181)**
- Window > Network opens a dockable panel for hosting, finding sessions, connecting and seeing connected peers. Closing its tab keeps the current session active.
- Trusted backup links preserve the turn of pending replication messages when status updates arrive faster than the link drains. Acknowledgments go out as soon as the worker consumes a frame (task 0738).

**Checked:** See tasks 0738 and 0834 for focused verification and limitations.

<!-- README -->
after: Shared projects support private join links, nearby passcode rooms, optional HTTPS rendezvous and a host-set participant limit.
  Open Window > Network to host, discover and join sessions on the same LAN and see connected peers.
