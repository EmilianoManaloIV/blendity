<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Paired Unity room

Run from the joined checkout using Python 3.11+. Stage and verify launch no editors.
Stage creates a new inspection copy. Run always stages a different fresh copy.
Use a scratch volume outside other projects, without redirected paths.

~~~powershell
$tool = 'tools/artist126/hub/paired/unity/paired.py'
$trial = 'D:/blab/rooms126/unity-pair-' + [guid]::NewGuid().ToString('N')
py -B $tool stage "$trial-inspect"
py -B -m unittest discover -s tests/artist126/pairunity -v
~~~

## Hub reservation

Use an isolated licensed test profile, idle editors and an exclusive Hub grant covering
one Blendity run and two Unity launches. Set ROOM126_SLOT_END to the grant end in ISO
format with timezone. Use the pinned joined executable with the 1331 paired command
and adjacent sender/pairbase.py. Use Unity 2022.3.22f1. At the original base the bridge
uses instance ID APIs rejected by the Unity 6000.6.7f1 reference assemblies.

The flag below authorizes local removal of disposable leaves 71–75, simulated
confirmation of a request for 71 to a local recording socket, cancellation, packaging,
asset removal and restore in the fixture. Only pass it for that purpose. Never reuse
a project, run the entry method by hand or copy the probe into a real installation.
The bridge stores project-specific EditorPrefs and writes under the test account's
LocalApplicationData/Blendity/UnityRecovery. Keep that profile for evidence.
Permanent expiry stays off. Replace the executable path below with the pinned build.

~~~powershell
$unity = 'C:/Program Files/Unity/Hub/Editor/2022.3.22f1/Editor/Unity.exe'
$sender = 'D:/build/Blendity-full.exe'
py -B $tool run $trial --sender $sender --unity $unity --authorize-fixture --frames 30000
py -B $tool verify $trial --sender $sender --unity $unity
~~~

## Evidence

Preserve the trial at its original path. Record the joined commit, binary hashes,
grant and observed launches. Inspect first.log and reload.log even on success.
A missing receipt, timeout, mismatch or failed process invalidates the trial.

- **Room.unity** uses the standard room project setup and discovery hold. The
  receiver connects to the protected sender from pairbase only. live.json requires
  a complete current inventory and successful ready submission. reload.json checks
  offline membership and the owned meshes of 10, 20 and 30 by GUID and file and
  metadata digests. These digests describe the two captures. Later verification
  rechecks the saved scenes and reports but does not reread individual mesh files
  or establish that the sender accepted ready.
- **Cases.unity** uses a separate local pairing. Like ProjectSyncTests it feeds fixed
  frames through LiveLinkStream and Apply. The local TCP listener only records replies.
  The first session stops before sync_end. Subsequent sessions use actual Unity
  destruction events and the preference choices from CatalogSettings to restore 71
  and unlink 72. The probe creates native meshes via StoreMesh and supplies scoped
  tombstones for 73–75. Local fixture actions remove the linked leaves.
  first.json records an edited mesh, an independent MeshFilter reference, and a private
  recovery bundle saved before CommitRecovery. On restart the probe checks the scene
  before replay, retries maintenance and checks the restored or retained GUID and its pin.
  It then uses the locally authorized two-way branch and compares the emitted reverse
  and cancel lines for the same durable event. Review both receipts and receipt.json.
- The interruption is a controlled transaction boundary. This does not test a disk
  fault, dialog clicks, source confirmation or deletion, live two-way delivery, expiry,
  rendering, or performance. A successful offline test suite gives no native credit.

## Isolating a missed removal (1363)

Run the normal command first. In the first session the probe saves the intact Cases baseline and
waits for a new receiver poll before deleting 71. It waits for another poll
before 72. Each deletion uses a separate Undo group. The baseline poll and
the event receipt each have a five second limit within the overall deadline.
A disconnect, pending decision or invalid inventory ends the trial. Keep the
failed directory intact. Never set preferences or replay a missing event to resume.

Both modes save the final Cases scene before packaging. Reload uses the saved
baseline and polls without resaving. A dirty reloaded scene before recovery
or the planned removal fails the trial. Both scene files must still match the
first-session hashes byte for byte, including lighting fields.

For a separately reserved comparison, create a new project and remove 71 in
the same update as its creation and the initial complete inventory. The interrupted
replay omits 71 in this mode and the first deletion skips the save and poll. The remaining proof requirements are identical.

~~~powershell
$compare = 'D:/blab/rooms126/unity-pair-fast-' + [guid]::NewGuid().ToString('N')
py -B $tool run $compare --sender $sender --unity $unity --authorize-fixture --frames 30000 --same-update
py -B $tool verify $compare --sender $sender --unity $unity
~~~

Filter first.log and reload.log for PairRemoval. Compare now and nextPoll
across baseline, undo destroy, destroy id, poll and accepted lines. The receiver
subscribes first. The observer samples state after its handler. A pending owner
with zero matches means no matching publication was observed before the hold.
A matching ID without an increment warrants investigation of the receiver guards.
Neither observation alone establishes why the event was missed. Compare deletions
in first.json (71 and 72, each 0 to 1) and reload.json (71, 1 to 2).
The separate pending-choice EditMode control is ReplayTests.
PairedDestinationRemovalRequiresLocalDecisionUnlessAutomatic in ProjectSyncTests.cs.
Run it only in a reserved disposable test project. Offline controls exercise
decision inputs and saved reports. They cannot establish native callback timing.

## Private mesh diagnostics

Use the fresh normal and separately reserved comparison commands above. Preserve
each failed scratch tree. After each run inspect the logs that exist, replacing
$trial with $compare for the comparison.

~~~powershell
Get-ChildItem -LiteralPath $trial -Filter '*.log' |
    Select-String -Pattern 'PairRemoval|PairRecovery|Exception' -Context 0,3
~~~

During initial packing for owner 75 the first rejected or throwing production guard stops the trial
in order Retired, Imported, Unused. Only a false result triggers a read-only
replay of that guard. The replay describes a later observation and can differ
from the original failure. Never treat it as authorization to continue.
For Unused, capture all PairRecovery lines from the first decision.
`baseline=` identifies the first dirty persistent object the earlier
1417 rule would have stopped on in this run, even if the new check accepts
it. `decision=` records the reason for an actual false result inside the
current production check, before `replay=`. A throw also fails the trial.
Do not infer an earlier trial's exact decision from a later observation.

The original default-resource checks still require exact hidden script
or texture types. The additional cases are non-editable built-in shaders
and hidden editor textures at their respective exact Unity paths. The
EventSystem script requires built-in uGUI 1.0.0 provenance, matching
main asset and GUID, a clean importer and the pinned 2022.3.22f1 source
and metadata bytes. A different package copy or editor revision with
different bytes stays protected. New cases also check loaded dependencies.
Package dependencies remain part of the normal scan.

After initial Unused rejects, keep the complete PairRecovery line. Its read-only
replay lists up to eight findings each for scene/mesh state, loaded links,
dirty objects and saved files. Each detail is capped at 240 characters.
An omitted count marks additional findings in that group. Inspection errors
are diagnostic failures. A clean replay cannot resume a rejected operation.
Unknown attributes do not establish writability. Do not clear flags, force a
save, change serialization or ignore packages. Saved YAML alone cannot exclude
loaded links or scene dependencies. Keep the full exception stack and both
phase logs if present. Only a completed run and successful verify count.

## Interrupted cleanup on restart (1429)

On reload, Retired and Imported remain mandatory. Maintenance checks Unused at the actual commit. When that check returns false, retain the decision line. The probe exercises the same **Keep original mesh** operation as the recovery panel. This pins the unchanged original, removes it from future paired writes and keeps its package. It never deletes or recreates the file. Failed deletion, exceptions, edited bytes, stale retirement or mismatched package cannot qualify. No diagnostic replay authorizes an operation.

The default verifier still requires a committed removal, vacancy and restore. Use a distinct fresh root for each reserved trial. For the retained outcome use the same reservation, environment, executable pins and authorization described above.

~~~powershell
$retained = 'D:/blab/rooms126/retain-' + [guid]::NewGuid().ToString('N')
py -B $tool run $retained --sender $sender --unity $unity --authorize-fixture --frames 30000 --expect-retained
py -B $tool verify $retained --sender $sender --unity $unity --expect-retained
~~~

Repeat on a fresh root with --same-update on run for comparison. The expectation only selects verification. A mismatch leaves the receipt for offline verification of the actual result. Report retained-pinned-reverse-cancel separately. It earns no deletion, vacancy, file reconstruction or expiry credit.
