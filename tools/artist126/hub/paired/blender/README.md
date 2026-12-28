# Blender paired room trial (1334)

Hub only. Use a joined checkout including the 1331 sender and its pairing command,
a matching Blendity build, Blender 5.2 and Python 3.11+. Record the checkout SHA
and binaries. Reserve the editor and GPU window first. Set ROOM126_SLOT_END to
the granted ISO deadline including offset. Select an existing scratch parent
outside projects. Stage and run are combined and refuse an existing trial path.

~~~powershell
$trial = "D:/blab/paired-" + [guid]::NewGuid().ToString("N")
$probe = "tools/artist126/hub/paired/blender/run.py"
$blender = "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe"
# Set $exe to the absolute joined Blendity executable.
py -3 -B $probe run $trial --blender $blender --exe $exe --allow-disposable-removal
if ($LASTEXITCODE) { throw "Inspect trial logs" }
py -3 -B $probe verify $trial --exe $exe
if ($LASTEXITCODE) { throw "Evidence mismatch" }
~~~

The flag authorizes removing only newly generated fixture objects in the
socket-free local process. Factory-empty runs save and reopen four blends under
local/. The small room GLB follows the 1318 dispatcher sequence. One mesh swap
is interrupted before inventory by an incomplete snapshot, then recovered on a
fresh session. A vertex edit and a separate object referencing another recovered
mesh must survive reload. Restore and Unlink decisions are reopened before replay.
Two-way uses the production operator execute method with a local confirmation
tuple and inert socket sentinel. Inspect local.json for the queued ready, reverse
and cancel lines. No UI clicks, expiry, source deletion or crash simulation.

A second factory session connects only to the Pairbase loopback sender. The
probe supplies the pair preference, checks the Office Ceiling owner hierarchy
and records flushed catalog readiness in live.json. This checks inventory only.
No source acknowledgement or material fidelity is inferred. Inspect local/output.log,
live/output.log and sender/sender.log on failure. Preserve the entire original
directory and executable for offline verification of sender inputs, receipts and
blend hashes. An incomplete trial cannot pass. Retry in a new directory.

Offline controls use `py -3 -B -m unittest discover -s tests/artist126/pairblender -v`.
