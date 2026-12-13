# 0167: Replicate shared projects between Blendity peers

- **Status:** accepted under the owner's approved shared-project plan
- **Requirements:** R-01, Q-05, Q-06

## Context

Live Link is a local, one-way bridge for other editors. Shared projects need two-way editing, durable local copies and a way to reconcile edits after a disconnect. See [ADR 0055](0055-live-link.md) and [ADR 0086](0086-livelink-discovery.md).

## Decision

- Shared projects are opt-in. Keep an independent journal and content-addressed blobs with each replica. Refer to scenes, objects and shared assets by stable IDs. Translate to native scene IDs at the scene boundary. Keep ordinary project files usable by the existing editor.
- An approved peer can host a session for up to four members. The host serializes commits and grants renewable, generation-bound leases over the ordered set of resources touched by an edit. Use a scene lease for an edit with unknown scope. Host loss ends the current live session and preserves local revisions. A new session cannot silently supersede another offline tip.
- Exchange authenticated, bounded messages through the collaboration transport. Use WebRTC data channels for internet connections, with optional rendezvous and TURN relay. Store project content only on admitted replicas. Keep session identity, membership and credential handling separate from the scene and its serialized assets.
- Merge replicas from a common revision. Apply changes with disjoint semantic identities or fields. Present conflicting values with their shared base and both recoverable branch revisions. Preserve documents and annotations as first-class records. Scope file creation to safe, project-relative destinations and verify every transferred blob before installation.
- The editor applies remote state on its owning thread. Transfer, persistence and expensive preparation use workers. Undo submits an inverse only against compatible committed state. Existing workflows enter collaboration only through an explicit user action.

## Consequences

An online replica holds the project until a participant returns or imports a saved copy. The editor surfaces connection state, lock ownership and unresolved conflicts. A LAN connection needs no public service. Remote sessions may need separately configured signaling or a relay.

See [task 0732](../tasks/0732-shared-projects.md), the [WebRTC data channel standard](https://www.rfc-editor.org/rfc/rfc8831.html) and [libdatachannel](https://github.com/paullouisageneau/libdatachannel).
