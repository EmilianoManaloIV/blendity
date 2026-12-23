# 1107: Godot receiver integration

- **Status:** in review
- **Authorization:** owner 1.2.5 plan, Hub 1107
- **Requirements:** R-05, R-06, R-10, R-11 (renderer, assets, filters and GI dispatch), Q-03 through Q-06 (tests, cost, preserve user edits, responsiveness)
- **Decisions:** ADR 0123, 0134 and joined ADR 0211
- **Implementation:** 1107
- **PR:** Hub

## Goal
Keep a complete linked scene through interrupted transfers and negotiate only installed renderer features.

## Scope
Godot client, framing, scene lifecycle and integration hooks. Feature logic, sender and reverse edit undo belong to peers.

## Likely files
Godot link_client.gd, link_stream.gd, link_applier.gd, link_discovery.gd (Hub version assignment) and plugin.gd. Tests under tools/ll125/tests/1107.

## Acceptance criteria
1. Preserve legacy offers and reject mismatched sessions. Clear pending work on reconnect and tab changes.
2. Keep incomplete snapshots out of saved scenes. Retire stale managed nodes on completion and preserve unrelated nodes.
3. Limit per-poll work and buffered data. Report failures.

## Tests and checks to run
Exercise fragmented frames, rejection, cancellation, replacement and packed scene reopen. Hub runs joined Godot, live interruption, offline reopen, timing and CI.

## Risks and edge cases
Late announcement, reused IDs, orphan nodes and expensive individual legacy messages.

## Documentation to update
Changelog fragment 1107.

## Outcome
On base 439a18a3, py tools/ll125/tests/1107/fixture.py accepted 70 frames and one complete sync. The interrupted prefix has zero commits. This checks the captured input independently of Godot. py tools/dev/changelog.py check passed. Independent CPU testing and review prompted legacy material, local child and scene-change fixes. The Hub tracks final review and joined evidence in returns/1107.md.

In an isolated copy of bridges/godot run Godot --headless --path <copy> --script <absolute path to tools/ll125/tests/1107/test.gd>. Engine tests, simultaneous live sync, saving a copy while connected and opening offline, and frame timings remain pending. Snapshots end at sync_end. Legacy meshes may follow. The client limits dispatch to 128 messages or 20 ms between messages, with 4 MiB headers, 64 MiB attachments, 100000 objects and 256 MiB snapshot wire bytes. Single apply and scene commit times need measurement. LL125 chunk transport stays unadvertised. Legacy scene names cannot distinguish same-named projects, and first migration assumes an unmarked prior scene matches.
