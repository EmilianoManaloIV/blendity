# Disposable volume sessions

Hub only. Follow the [joined sandbox procedure](README.md#joined-sandbox-for-j1130)
with the clean joined revision of rounds 1381 through 1386. Add
`--supplement` to **both** sandbox.py stage and run. Use fresh short paths,
Python 3.11+, the matching full Windows release objects and runtime, the
staged sender link, and a fresh UE 5.8 LobbyEditor build. Staging needs
the Unreal header and client instrumentation helper, the Godot companion
script and all four updated probes. The helper edits the staged plugin only.
Use isolated disposable projects, disable automatic connections, and retain
the Hub kill-on-close process job, deadline and explicit editor slot.
No editor or sender is needed for `py -3 -B test_supplement.py`.

The original five cases and walk checks run first. Mixed and Freight
probes additionally observe the local wall and untagged crossing there.
Each extra case gets four fresh processes and one sender. Each sender
barrier has 420 seconds within a 900 second process group deadline.
On timeout or nonzero exit inspect logs and start a fresh stage.
Never resume a partial directory.

| Case under run/supplement | One-based ticks |
| --- | --- |
| controls | Gallery and Alarm, all enabled, trigger off, primitive off, mesh off, all disabled, reconnect disabled, restore |
| wall | Fit 66 separate brick boxes, reconnect, refit after shifting the first column left 250 mm |
| wall/ offline logs | After all five processes exit, reopen saved wall projects with four new receivers and no sender |
| legacy | Enabled sites with no VG1 offer |
| effects | Hall exposure 2 then 3 with the same key, rain, navigation exclusion and pool profiles |

Source space is metres, Y up. Controls use owner 20 trigger part 1,
21 box and 22 mesh at X 0, 5, 10 and Y 1. Wall owner 10 uses the native
box fit on each authored island, not a whole-mesh automatic decomposition.
Inspect the actual source-N.scene and fixtures.json hashes. plan.json
binds phase order and session tokens to the revision and sender digest.
The sender writes sessions.jsonl with actual cumulative counters. After
the last old-session acknowledgement it stops the listener and waits for
all four ENGINE.closed receipts before announcing port2.txt. Each
ENGINE-N.ok must contain the current session token. The offline launch
keeps VG_RUN at wall and sets VG_CASE=offline and VG_OFFLINE=1.
Check pids.json, exit.json, commands and logs separately for both launches.

A successful scheduler return establishes process and sender checks only.
Use the joined journal.py and original check.py separately, retaining
each engine's native journals and sidecars. Inspect actual sync completion,
handshakes, saved projects, unmanaged identity, callback coverage, local
bindings, paths and gameplay. Member labels are authored but absent from
src/scene/vg124/wire.cpp member_json. No installed cell ownership receipts
are provided here. Missing evidence blocks qualification.
