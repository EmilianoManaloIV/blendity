<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Godot paired room trial

Python 3.11+ from a joined checkout. Offline controls need no sender or engine.

~~~powershell
py -B -m unittest discover -s tests/artist126/pairgodot -v
~~~

## Hub only

Reserve the editor and GPU window first. Use the joined 1331 sender module, its matching full
Blendity executable with pairing enabled and a nonportable Godot 4.7 executable that stays in
the launched process. Record the build revision and binary paths beside the trial. Set
ROOM126_SLOT_END to the granted ISO deadline including offset. Use a short new absolute path
under an existing scratch directory outside all projects. Do not point at an existing trial.

~~~powershell
$probe = 'tools/artist126/hub/paired/godot/paired_godot.py'
$trial = 'D:/scratch/new-godot-1333'
# $sender and $godot are absolute executable paths
py -B $probe run $trial --sender $sender --godot $godot --authorize-local-fixture-actions
if ($LASTEXITCODE) { throw 'Inspect trial logs before starting a fresh trial' }
py -B $probe verify $trial --sender $sender
~~~

Run stages its own fresh projects, copies the production addon and supplies separate user profiles.
There is no resume or run-existing-project option. The switch authorizes local removal, reverse
confirmation, cancellation, simulated source responses and expiry of disposable catalog data.
The local process extends project_catalog_test.gd. It uses native files, scenes and UndoRedo with
a captured transport. Protected Restore and Unlink replay after a saved scene reload. Read local.log
for the interruption after a Recovery rename, retained artist bytes and shared material checks.
No source process is running for these actions.

The second process connects to the 1331 loopback port with discovery off and Protected Sync only.
It rejects root operations and sends only ready on the catalog channel. Inspect live.log for the
ROOM1333 JSON with sync126, inventory126, the flushed ready frame and ten native owners before
and after reloading user://room.tscn. Verify rechecks the logs and receipt hashes offline.
Keep the sender binary and the whole trial at their original paths including sender/connect.json and sender/receipt.json. Hashes detect changes
after capture and assume a trusted local runner. A timeout, diagnostic or missing receipt fails
the trial. Inspect logs and restart at a new path.

A flushed socket write cannot establish source acceptance. The trial does not exercise a live
two-way source decision, interactive dock, process crash, editor restart, rendered output or latency.
Use separate Hub checks for those. This round grants no native acceptance by itself.
