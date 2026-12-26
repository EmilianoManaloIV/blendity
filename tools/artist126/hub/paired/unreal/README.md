<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Paired Unreal room trial

Round 1335 covers parts of 033–040 and 097. Run the offline checks from the checkout with Python 3.11+.

~~~powershell
py -B -m unittest discover -s tests/artist126/pairunreal -v
~~~

## Hub procedure

Use a joined checkout with 1331 pairbase and its registered pairing command, a matching full sender
and UE 5.8. Follow the [verification-only sender instructions](../sender/README.md)
if the joined build lacks the local pairing command. Pin the overlay and binaries.
Reserve build, editor and GPU time through Hub. Record revision, binaries, slot and logs.
Set ROOM126_SLOT_END to the granted ISO timestamp with timezone. Pick an unused short absolute path
under an existing scratch directory outside any project. Keep this local directory private.

~~~powershell
$p = 'tools/artist126/hub/paired/unreal/pairunreal.py'
$t = 'D:/scratch/pair1335-a'
$ue = 'C:/Program Files/Epic Games/UE_5.8/Engine'
$editor = "$ue/Binaries/Win64/UnrealEditor.exe"
$sender = 'D:/build/Blendity.exe'
py -B $p stage $t
if ($LASTEXITCODE) { throw 'Stage failed' }
& "$ue/Build/BatchFiles/Build.bat" LobbyEditor Win64 Development "-Project=$t/Live/Lobby.uproject" -WaitMutex -NoHotReload -MaxParallelActions=4
if ($LASTEXITCODE) { throw 'Build failed' }
~~~

Check that the path and stage token match the newly generated empty Lobby. Enter the printed token
only to authorize removal of the disposable transient ramp twice and a local confirmation simulation.
No other project or sender action is authorized. Start from a new stage after any failure.

~~~powershell
$token = Read-Host 'Approve transient ramp removal in this trial only by entering its stage token'
py -B $p run $t --sender $sender --editor $editor --approve-remove-ramp $token
if ($LASTEXITCODE) { throw 'Trial failed' }
py -B $p verify $t --sender $sender --editor $editor
if ($LASTEXITCODE) { throw 'Evidence failed' }
~~~

## Evidence and limits

Round 1373 requires a new stage, rebuilt module and matching pairbase helper. Discard old
watcher assumptions about sender-first order. The live editor writes Live/ready1335.txt
after authorization and editor readiness. Only then does the 90,000-frame sender start.
The launcher checks editor liveness during pairing and publishes Live/port1335.txt by
rename after writing the validated pairing. Retain both handshake files. Allow up to
360 seconds for readiness, 180 for sender pairing, 360 for capture, 300 for clean sender
exit and 360 for cold reload, all subject to the slot deadline. Keep external job containment.
Prelaunch Content must be empty. Recheck under the same account. Only empty Collections
and Developers/<local user>/Collections trees may remain there.

The copied module connects to the pairbase loopback port. Pair1335.inl checks the production
Inventory checkpoint and outgoing ready for ten owners and three mesh snapshots. It interrupts
commit_catalog at the final predicate on a synthetic recovery move and checks the original bytes.
It removes owner 30 and calls ResolveMissing126 for Restore. A new session must advance the epoch,
recreate the mesh actor and retain the edited component tag on owner 10. During each local resolution
the mesh and material pointers on that component must survive.

On the second removal, protected Request must refuse. The probe injects two_way locally for two
Request calls, drains reverse as if sent, forces Revalidate invalidation and drains cancel, all
within one tick. It restores protect before Unlink. These messages never reach Blendity. The second
process skips Client.Tick and checks saved live.txt and sealed catalog126.bin through Open and
Decode1319. The launcher checks both files remain unchanged during cold readback.

Keep stage.json, proof.json, sender receipts, Live/live-report.txt, Live/cold.txt, Saved data and
logs in place. Inspect Live/Saved/Logs/Lobby*.log on failure. Verification checks local evidence
and binaries. It cannot attest source receipt of ready, source confirmation or Undo, automatic
restore, expiry, physical crashes, arbitrary asset edits, baked packages or saved level persistence.
## Round 1394 retry

In pairue3, Lobby.log tick 406 ended after ready revision 5 and local Restore.
The saved inventory advanced to 10 with event 0. The previous second-ready check
required event 1 before the confirmed reverse request could commit it. The combined
failure message did not identify the first failed predicate.

Under a fresh Hub reservation, repeat the entire procedure above with a new path,
token, compiled module and matching pinned helpers. Preserve pairue3 unchanged.
In Lobby.log inspect Pair1335 pass and stage on failure. Expect ready event 0 twice
with advancing epochs, reverse event 1 and cold event 1. Revisions depend on the run.
Require the exact reverse and cancel payloads and both run and verify to succeed.
A local ready log alone gives no recovery or sender acknowledgement credit.
