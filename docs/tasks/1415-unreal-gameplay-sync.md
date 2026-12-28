# 1415 Unreal gameplay listeners through volume sync

- **Status** in review, authorized by Hub for #555, Q-03 and ADR 0055. Base 925895597.
- **Scope** disposable Unreal gameplay hooks and CPU controls only. Preserve editor and crossing observations, wall work owned by 1416, production behavior and existing gates.

## Acceptance

1. Start a real game world before the controls connection. Keep its listener alive across the initial apply, disconnect and new connection. Bind native group delegates before gameplay activates the actual baked snapshots. Retain ordered raw callbacks and ticks around both transport windows.
2. Require actual sync receipts, receiver and listener continuity, owner/profile identity and a real positive gameplay crossing on the same listener. Keep gameplay sync distinct from editor attachments and the later 24-frame probe. Do not manufacture empty events for missing groups or unsupported modes.
3. Fail closed on incomplete lifetimes, lost listeners, stale transport, mismatched bindings or missing controls. Keep earlier capture evidence immutable. Run independent CPU tests then review. Hub owns native compile, live verification and qualification.

## Lifetime and evidence

In Mixed tick 1 and controls 1–8 the staged observer creates a separate
begun-play world before ConnectTo. Its pre-spawn subscription watches each
real alarm group before deferred initialization. In the staged client
the observer consumes every applied message before the next one can
replace it. It resolves live VG1 members with the receiver itself and
activates the alarm before sync_end. Unsupported intermediate changes
fail closed. Between syncs it consumes the actual editor bakes. The
game world uses native trigger policy and physics.
The same sink, world and pawn survive the controls transport break. The
retired actor remains monitored through disconnect, new handshake and
resync, until the next snapshot replaces it.

Review game-open, game-wire, game-pump, game-closed, game-attach, game-ready and
game-seal in the raw capture against the sent hello and applied sync_end
receipts. Each active game-wire row must have a fresh post-physics frame recorded after the native group tick returned. Game-event records are distinct from game-control callbacks,
editor listeners and the existing independent 24-frame crossing.
An enabled snapshot requires a real Enter and Exit from the observed
owner and part. A retired snapshot depends on the earlier successful
windows. The listener subscribes before initial connect. No group exists
until the alarm arrives on the wire. Missing evidence, unexpected callbacks and
unmonitored modes block qualification. Freight, wall, legacy and effects
lack this alarm route. Label, scope and environment claims remain open.

Hub must stage the combined 1415/1416 pin in new scratch, build matching
UE5.8 LobbyEditor and sender, then run all peers and reopen offline under
a new grant. Retain original gates and verify callback and raw receipt
provenance. CPU tests and archived wire replay cannot prove native behavior.
