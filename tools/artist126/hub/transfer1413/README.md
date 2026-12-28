<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# 1413 mirrored checker transfer

The Python relay uses the focused 1407 tests in a **new joined blendity_tests**
binary built with this round. A normal installed Blendity executable cannot
serve this protocol. Outside this relay leave BLENDITY_TRANSFER1413 unset.
The normal 1407 test still runs without interactive input.

## CPU preparation

Use Python 3.11+ and a fresh absolute scratch path outside any checkout or
project. Stage and verify launch no editors. Stage is optional inspection
and must use a separate directory from run.

~~~powershell
$tool = 'tools/artist126/hub/transfer1413/transfer.py'
$root = 'D:/blab/rooms126/checker-' + [guid]::NewGuid().ToString('N')
py -B -m unittest discover -s tests/artist126/transfer1413 -v
py -B $tool stage "$root-inspect"
~~~

## Exclusive Hub slot

Request one licensed Unity 2022.3.22f1 Built-in batch editor with a fresh
profile, three sequential short CPU test processes and local loopback.
No separate GUI sender, GPU rendering, user projects, install or pairing.
Reserve ten minutes for a first attempt (estimate, not measured). The first
connection has a 300 second limit and the editor observer has 240 seconds
from entry. Use an external kill-on-close watchdog for the entire process
tree. Allow shutdown time before the Hub release. Confirm previous release
and idle, exact joined test binary and checkout, Unity hash and isolated
environment before launch. Set ROOM126_SLOT_END to the timezone-qualified
deadline inside the grant. The runner reserves 30 seconds for shutdown.
Do not stage over an old trial. Use a fresh root for each version or rerun.

~~~powershell
$unity = 'C:/Program Files/Unity/Hub/Editor/2022.3.22f1/Editor/Unity.exe'
$sender = (Resolve-Path './dist/windows/blendity_tests.exe').Path
py -B $tool run $root --sender $sender --unity $unity
if ($LASTEXITCODE) { throw 'preserve failed trial' }
py -B $tool verify $root --sender $sender --unity $unity
if ($LASTEXITCODE) { throw 'verification failed' }
~~~

## Evidence and limits

Keep the root, joined commit and executable hashes. Require run and verify
exit zero. Inspect unity.log and each mode's sender.log and receipts.
The embedded observer disables discovery and checks unpaired sessions.
The relay feeds the actual hello into parse_offer and sends the negotiated
session_line and original adapter chunk fields and bytes over loopback.
It frames the single-slot object, ordinary mesh, dummy page and matching
binding and supplemental mesh. Both GLBs come from the TCP Link worker.
This exercises transfer and application, not production scheduling or
rendered lighting. The emitter compares reassembled geometry to the asset
checked alongside those worker bytes by 1407. That test verifies raw
tangent values and handedness. Unity's BuildMesh does not assign a tangent
channel. Check the six split vertices, winding, normals and UVs instead.

In asset and ordinary modes require exactly one applied revision and
persistent mesh identity across both arrivals and chart application.
In retry mode the observer edits UV0, checks rejection without replacement,
then restores its own edit before the single fresh retry. The adapter
processes the actual receipts and rejects stale and duplicate ones. Sender
success requires both named 1407 results, positive checks and zero failures.
Each step file contains cumulative frame count, owner and revision. Its
.ok file contains the native GUID. Preserve failures including missing
markers, unexpected retries or mismatched GUIDs. Never fabricate a receipt.
No atlas r2–r8, paired recovery or fallback claims follow from this trial.

The interactive variant offsets UV2 V by 0.125 on the second triangle so a
weld across the diagonal fails even when positions and UV0 still match.
The two original 1407 controls run unchanged first. Inspect Checker1413
materialPresent and matchesReusable in unity.log. The fixture provides a
slot alias and no legacy material payload. Bulk application requires the
actual reusable material on the renderer. Later ordinary and chart frames
can resolve that slot again. Their material observations are diagnostic,
and a geometry pass does not certify persistent material appearance.
