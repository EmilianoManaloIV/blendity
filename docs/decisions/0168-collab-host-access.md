# 0168: Separate collaboration admission, permissions and host authority

- **Status:** accepted under owner's approved collaboration upgrade
- **Date:** 2026-12-13
- **Requirements:** R-01, Q-05, Q-06
- **Supersedes:** the admission and host-loss rules in [ADR 0167](0167-shared-projects.md)

## Context
The #536 peer route admits an approved transport into the canonical revision store and ends live hosting when the host disconnects. The new session flow needs distinct admission, access and hosting decisions.

## Decision
- Keep signaling separate from admission. A secret-bearing private link or a generated session passcode supplies a mutual proof bound to the connection. An admitted public guest starts as a viewer. Public links use authenticated HTTPS rendezvous for the offer and answer. After host confirmation, a guest signs the session ID and both connection digests with its device-local Ed25519 key. The public key fingerprint supplies the permission principal. Use the verified Monocypher 4.0.3 source for signatures. Admit each connection before attaching project channels.
- Enforce resource permissions on the host, including history and offline operations. Filter the replica before serving a guest. Viewer render data cannot be treated as confidential once delivered. Workflows that cannot safely filter a resource refuse it.
- Nominated successors hold trusted full replicas. The approved voter configuration governs election and durable commits when succession is enabled. A minority may preserve work offline. It cannot publish authoritative changes. Use a planned handoff while quorum is present.
- Keep board records independent by card and field. Use the same history, review and publish boundary as scene edits.

## Consequences
Private LAN joining and the portable Windows candidate are first. Public access requires verified policy enforcement. Automatic succession requires three voting devices to tolerate one loss. The remaining weekly allowance includes a ten percent verification reserve. A single PR carries the reviewed rounds.

References [WebRTC data channels](https://www.rfc-editor.org/rfc/rfc8831.html), [HMAC](https://www.rfc-editor.org/rfc/rfc2104), [Raft](https://raft.github.io/raft.pdf), [Monocypher Ed25519](https://monocypher.org/manual/ed25519).
