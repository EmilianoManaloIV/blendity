# Paired catalog checks for 033–040

Run from a checkout with clang++ (C++17 and platform SDK), PowerShell 7 and Python 3.11+ with NumPy.
The Python bundled with Blender works standalone. On the Hub machine use PowerShell.

~~~powershell
$python = 'C:/Program Files/Blender Foundation/Blender 5.2/5.2/python/bin/python.exe'
& $python -B tools/artist126/hub/catalog/run.py
if ($LASTEXITCODE) { throw 'Joined checks failed' }
& $python -B -m unittest discover -s tests/artist126/catalogqa -v
if ($LASTEXITCODE) { throw 'Negative checks failed' }
~~~

The runner builds a temporary executable from the checkout. A missing dependency or failed stage
stops the run. No editor or network connection is used. The separate Unity bundle test creates
and removes a unique disposable folder in bridges/unity/RecoveryCheck.

## What crosses the boundary

The driver pairs a real syncsender::Peer and produces ll125, sync126 and inventory126 lines.
The original ready, reverse and cancel payloads from the three executable adapters go to
recoverywire::Remote::receive. Checks include rejection before readiness, stale sessions and
epochs, an edit in progress, wrong policy, duplicate events and cancellation. A pending reverse
is eligible for source review only. The source UI, final confirmation, Undo and socket pump
are outside this test. Restore follows replay here. No destination is credited with sending
a catalog126 restore request.

| Route | Executed offline | Limits |
|---|---|---|
| Unreal | Production JSON, State, Catalog and source ledger. Owner 9007199254740991 round-trips. Mixed membership containing 2^53 and a singleton above it must produce no inventory. Truncated input and stale binding are rejected. Separate source root delete and restore retire and return the same private mesh bytes. | Minimal feature offer, synthetic native users, local loss and event. No actors, packages, game thread or native persistence. |
| Blender | Production hello, dispatcher, receipt queue and operators. Interrupted snapshot, recovery with edited bytes past seven days, local confirmation and cancel, Restore and Unlink across simulated reopen. | Round 1318 provides native doubles, snapshot and mesh fixtures. No RNA, physical save or independent file users. |
| Unity | Production Hello, stream framing with withheld LF, session and SyncScope. unity.ps1 compiles AcceptCatalog and Submit directly from LiveLinkCatalog.cs. Separate RecoveryBundle checks exercise actual disposable files. | Synthetic legacy hello, native inventory, preferences, current state, event and SendCatalog sink. No editor routing, approval UI or AssetDatabase. |
| Godot | Static only. Read flat dictionary literals from the client and catalog, substitute sender values and synthetic event, then validate synthetic replies with Remote. | No GDScript execution, serializer, user data or actual acknowledgment. Syntax changes can require updating the extractor. |

No result covers every asset type, ordinary unpaired mode, automatic expiry across engines,
production-size inventories, timing, process crashes, project migration or simultaneous editors.

## Disposable native follow-up for Hub

1. Reserve an editor window and use one joined revision for sender and each receiver. Record SHA,
   binaries and bridge versions. Use fresh isolated profiles and a new saved scene in each disposable
   project. Pair a saved source with durable identity, a leaf with a private mesh, another sharing a
   material, and a locally edited copy. Retain a baseline of IDs, references, bytes and settings.
2. In a fresh copy of bridges/godot with isolated user data, run
   `godot --headless --path <copy> --script res://project_catalog_test.gd`. Repeat with
   project_sync_test.gd and scene126_test.gd. Inspect exit diagnostics and leak reports.
   Run Unity ProjectSyncTests in EditMode. Inspect native mesh GUIDs, Blender pins and scene
   ownership, Godot private GLB/PNG copies and Unreal private mesh descriptions separately.
3. Capture both wire directions. Stop before sync_end and interrupt a storage write on separate
   copies. Verify no new ready or cleanup, then reconnect with a new session, complete inventory
   and verify stable destination and a fresh epoch. Reject old replies and incomplete inventories.
4. In Protected Sync, remove a linked leaf and try Restore and Unlink on separate copies. Save,
   restart and verify restored identity or continued detachment. Test automatic replay separately.
   In two-way mode decline locally, then confirm locally and cancel, then repeat with Keep Source.
   Verify no source change in all three. Only a fresh event plus explicit source confirmation
   should remove the intended leaf. Check Undo, replay, stale requests and sibling survival.
5. Replace a private generated mesh and inspect recovery before and after reopen. Verify shared,
   edited and unowned data survive. Exercise default and overridden retention only on disposable
   copies with local authorization. Record unsupported cases separately. Never alter the host clock.
