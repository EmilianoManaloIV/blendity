# 1288 Pair Live Link sender sessions

Status: in review
Plan 1.2.6 items 005, 020–040 and 049–056. ADRs 0211, 0212, 0215.

## Scope
In src/editor/livelink.cpp, livelink.h, livelink_window.cpp and artist126/syncsender, connect the local saved project revision provider to explicit pairing and the existing per-peer transport. Preserve other capabilities. Add tests/artist126/syncsender and a changelog fragment.

## Acceptance
- Provide a local pairing action for a saved workspace. Require exact project, branch, scene, ready binding and advertised versions before scoped traffic. Retire on stop or context change. Legacy peers continue exact transfers.
- Order session and pairing before paired snapshot, including late hello. Bind transient mesh GLB and selected texture frames to session, owner and revision. Preserve UVs, slot order, persistent material tokens and channel matching. Keep unsupported and ambiguous cases safe.
- Send complete source inventory with durable revisions to recovery peers on connect, membership changes and reconnect after a policy change. Stop paired sessions on policy changes because bridges pin the initial mode. Scope explicit removals and same-session Undo. After reconnect, require an explicit local restore of the selected source for a paired destination before replaying it. Default to protected sync. Never infer permission for destructive actions from wire or absence. Require native transactions for recovery maintenance and reverse edits.
- Check focused CPU fixtures for pairing rejection, payload fields, mixed peers, inventory, removal and restore order. Syntax check Windows sender units. Hub owns joined socket, engine, persistence, UI, render and stress verification.

## Implementation and limits
The sender also adjusts src/editor/ll125/ll125_session.h and .cpp to mask unpaired project features. An already-ready socket cannot be individually revoked. A late explicit mismatch stops the listener before comparison. Same-session automatic root restore requires Undo or Redo. A local selection is required to request a restore across sockets. Inventory membership comes from the source scene even when a renderer is invalid. The provider persists revision ranges. Bridges own native checkpoints. No ACK, reverse delete or maintenance authority comes from pairing.
Shared maps with valid bindings use the exact PNG route only for png126 and alpha126 peers. Other shared maps are held. Use separate map sources and supported formats for those bridges.

## Verification
Focused contract suite covers pairing admission, revision framing, exact identity, inventory, protected defaults, stale revisions and restore barriers. A scratch loopback fixture extracts the production inventory, root and reservation bodies with fixture scene, alias and session state. It uses the real net server and persistent provider. It does not run Link::tick or verify policy stop in the editor. Live receiver and joined UI checks remain with Hub.
