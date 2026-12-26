# Unity lane for the shared room

Only Hub runs native stages in a reserved four-editor GPU window. Use the
joined candidate, Built-in, Unity 2022.3.22f1 and fresh absolute lane paths
outside existing projects. No installation. Unity needs graphics even in batch
mode. Do not add -quit or -nographics.

## Offline

From the repository root run

    py -B -m unittest discover -s tests/artist126/unity1375
    py -B -m unittest discover -s tools/artist126/hub/room
    py -B tools/dev/changelog.py check

## Authorized runtime only

The four1374 orchestrator imports adapter.py. For each row call
`argv, cwd, env = adapter.launch(root, mode, exe, prefs, run)` and use
`subprocess.Popen(argv, cwd=cwd, env={**os.environ, **env})`.
Keep the returned handle. The generated command is

    .../2022.3.22f1/Editor/Unity.exe -batchmode -projectPath ROOT/unity -executeMethod RoomProbe.Four -logFile ROOT/MODE.log

| Mode | Root | Requests in order |
| --- | --- | --- |
| live | empty live_root | initial, changed, reconnect, deleted, saved |
| offline | same live_root | reopened |
| clean | empty clean_root | clean |

Use one common scratch parent with source/room.json and changed.json.
Wait for MODE.ready JSON matching the hex run and child PID. Publish each
PHASE.request.json atomically with run, phase, port and sender PID. Use
the same loopback endpoint until save. Use two zeros offline. Wait for
PHASE.result.json before advancing. Keep Unity connected while Hub slows
one peer and reconnects each individually. Change both Office Ceiling maps
to Assets/room/changed/albedo.png (invert RGB), delete only 12 after all
reconnects. Keep the sender available through save and clean import.
Wait for exit code zero before reusing the saved project. Reopen holds
discovery and uses separate preferences. Require adapter.verify(live_root,
clean_root, run) to return True and independently verify relay traffic,
process lifetimes, sender and candidate provenance in Hub.

Watch startup including import, every barrier and exit from outside Unity.
Suggested limits are 600 s, 180 s and 60 s respectively. The probe polls
ROOT/abort and caps updates at 2700 s after startup. On failure signal abort,
wait 10 s, terminate only owned child handles still running and retain logs
and scratch evidence. Never reuse a failed directory.

## Interpretation

Stages 0 through 6 follow the table. Inspect Ncamera40.png (640 by 360)
and Nactual.png versus Nflat.png (128 square upward ceiling control).
RGB sidecars are bottom-up. Exact comparisons assume the same graphics
device and settings. Keep mismatches for investigation. The flat control
isolates the ceiling. Camera 40 gives a wider view for manual comparison.
Stair removal is gated on native inventory, helper IDs, mesh and slots.
Collision entries record type, trigger, enabled and bounds. Empty inventories
and absent UV2 do not demonstrate populated collision or baked lighting.
This unpaired fixture checks local scene recovery, not paired deletion policy,
asset expiry, preview latency, other pipelines or cross-engine render parity.

Unity holds discovery and yields editor updates for one second before
reconnecting. Hub must serialize the scheduled second connection after
the first relay closes. The grace period alone cannot guarantee ordering
under load. Treat any overlapping or rejected connection as a failed trial.

The shared room probe and Four.cs also compile offline against 6000.6.7f1.
Keep the 2022.3.22f1 runtime gate for this lane. Preserve native object
IDs as exact JSON integers as described in ../../room/README.md.
