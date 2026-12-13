## 2026-12-13 (round 738): Elect a trusted collaboration host

**Asked:** Recover shared hosting after a device leaves while protecting committed project data and access settings.

**Changed (task 0738, ADR 0168)**

- Added a worker-side coordinator for a fixed set of trusted voting devices. A majority elects a host and acknowledges its log entries. Each entry identifies a full project and administration snapshot. The host can transfer leadership to a caught-up nominee, and committed state can rank or temporarily exclude nominees within the provisioned roster.

- Added a bound voter-channel codec, verified project-history transfer and restoration, and operation receipts for majority-acknowledged writes and fresh administration reads. Election timing takes both log freshness and successor rank into account.

- Added dedicated voter associations over PeerTransport. Both sides prove possession of the Ed25519 keys pinned for the provisioned roster before exchanging private frames. A new nomination first reaches an eligible backup. A failed replica or a higher-ranked voter without quorum cannot indefinitely suppress the surviving majority.

- Added the serial editor-worker actor for explicit backup enrollment and recovery, signed voter-link exchange, deferred project and administration commits, and one-use fresh admission checks. Trusted backups install verified committed snapshots locally while the host activates revisions through the majority gate.

**Checked:** The Windows and WSL Linux SDK suites each passed 1,485 checks in 27 focused scenarios. Native loopback covered two-voter transfer, three-device host loss with an unconfirmed edit, trusted follower restoration and one-use admission. The disk-failure test fenced a live writer and reopened its state directly. A separate process-termination probe retained the last acknowledged vote. The Hub verifies the joined editor and physical devices.

The joined editor regression now connects the two backups first so they elect a host before the provisioner joins. Once all three voters have authenticated their links and applied the published note, the test stops the elected host. It checks that a survivor restores the head and seat limit, admits a filtered guest, and publishes to the remaining replica.

<!-- docs/ARCHITECTURE.md -->
after: | `net::get`, `download`, `sha256`
| `collab::Succession` (`core/collab_succession.cpp`) | Persists elections and snapshot-log commitments in a private `collab::Store`. The serial editor worker adapter stages project and administration data and connects trusted device identities via dedicated voter associations. | Raft elections and current-term majority commitment (task 0738, ADR 0168) |
