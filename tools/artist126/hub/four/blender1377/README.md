# Concurrent Blender room observation

Run the offline controls at the repository root with
`py -B -m unittest discover -s tests/artist126/blender1377` and
`py -B -m unittest discover -s tools/artist126/hub/room_blender`.

## Authorized Hub window only

Use four1374 to supervise the sender, relay and editors. Reserve the slot,
confirm idle and pin the sender, Blender **5.2**, staged bridge, P4 probe,
adapter, original source/room.json and changed.json in the trial receipt.
Use a new scratch parent outside projects. Make empty sibling directories for
live and clean. Keep sender prefs isolated. The Hub calls the following once
per mode and starts the returned command without a shell, merging the extra
environment and capturing stdout and stderr.

```python
from tools.artist126.hub.four.blender1377 import adapter
argv, cwd, extra_env = adapter.launch(root, mode, blender_exe, prefs, run)
```

The live and clean commands have this form. Offline adds
`--offline-mode` before `-P` and reuses the live root.

```text
<blender.exe> -b --factory-startup --disable-autoexec --python-exit-code 1 -P <native.py> -- <root> <mode>
```

1. Wait for live.ready with matching run and PID. Atomically issue
   PHASE.request.json with run, phase, port and sender PID. Wait for
   PHASE.result.json at each barrier. Capture initial, then changed after
   inverting the ceiling RGB. Keep the same sender and port through saved.
2. Issue reconnect only on Blender's turn. Other lanes remain connected.
   LINK.connect disconnects before opening the new loopback socket. Wait for
   every lane before deleting 12. Request deleted and then saved. Wait for
   zero exit. Keep the sender available for clean.
3. For offline.ready request reopened with both numbers zero. P4 opens
   room.blend with scripts disabled and inspects the native mirror without
   connecting. For clean.ready request clean against the same post-delete
   sender. Require fresh PIDs, zero exits and
   `adapter.verify(live_root, clean_root, run) is True`.
4. Arm an external process-tree watchdog **before launch**. Bound every
   barrier and exit inside the reserved window, leaving cleanup time. The
   internal 45-minute deadline cannot interrupt a stalled native call.
   On timeout, early exit or mismatch write abort in every lane and the
   sender root, stop only trial-owned processes, retain logs and all evidence,
   confirm idle and report failure before releasing the slot.

## Evidence boundaries

P4 capture and reopen read actual mesh faces, packed pixel rows, shader links
and position/UV corners. The lane adds owner transforms and visibility flags,
including cameras 40 and 41. The wire observer forwards each mesh unchanged.
A clean sync has zero delete events, while the live post-delete link needs
exactly one. Compare fresh contents without reusing per-mirror mesh UUIDs.
The Hub independently verifies source manifests, process overlap, slow peer,
relay timing, request order and artifact hashes. This background probe cannot
prove rendered camera pixels, viewport latency, populated UV2, collision,
paired recovery or other engines. Never use a real project.
