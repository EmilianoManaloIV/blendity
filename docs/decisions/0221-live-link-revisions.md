# 0221 Live Link placement and revision messages

- **Status:** approved under 1.2.6 rounds 1158 and 1160
- **Requirements:** R-01, R-06, Q-03 through Q-06

## Context
A shared asset can serve several placements. Background previews can arrive after a deletion or branch switch.

## Decision
Extend ADR 0212 for negotiated peers only. Use opaque case-sensitive ASCII tokens of 1 to 128 letters, digits, underscores or hyphens. Project, branch identity and scene scope each persistent object instance and its component. Use the persisted instance token through rename. Allocate a fresh instance for each duplicate. Reference assets by kind-qualified token independently of placement. Never use a display name or Git ref spelling. Keep legacy bindings intact.

Send flat JSON with string fields type (revision126), project, branch, scene, object, component, asset (empty if absent), revision (canonical positive decimal uint64), op and, for ack only, ack_op. Allocate revisions monotonically per object. Compare component updates within their stream. A preview may finish or cancel at its own revision. Retain the last complete result separately. Delete and explicit restore use root and an empty asset. These are object-wide barriers. Reject ordinary writes to deleted objects and all pre-restore work. Acknowledge applied operations only. Repeat identical envelopes without applying twice. Payload integrity and matching source dependencies belong to the transport and payload handlers.

## Consequences
Persist watermarks and tombstones with native state across reconnects. Validate the scope against trusted local state and commit only after native success. Branch changes select separate state. Retain delete history until retiring the scope.

## Native persistence
Preserve numeric placement IDs from the scene. When deletion leaves a gap at the top of the allocator, store its next safe ID in owner_floor126. During linked Undo, carry forward the allocator floor separately from restored object values. A retained placement registry guards grants across reconnects. It cannot prove that a copied project has the same owner.

Allocate a kind-qualified material token once per independent resource. Share that token through renderer references, snapshots and reloads. Native scene and material files carry live_link_id126. Keep comparison-only serialization independent of fresh tokens so equal values still compare equal. Older files without tokens retain their values and acquire identities on migration. Never treat a path as an ID.
