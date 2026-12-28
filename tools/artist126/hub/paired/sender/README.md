# A protected sender for native room trials

Use Python 3.11 or later. Run the offline controls from the checkout with
`py -B -m unittest discover -s tests/artist126/pairbase`. They generate and verify
the canonical room with the native process simulated.

## Hub verification build

The base at f0e27e882 only offers pairing via the clipboard button. In a disposable
verification build, include `<cstdio>` at file scope in src/editor/livelink_window.cpp
and insert this line in Editor::livelink_command immediately after the verb declaration.

~~~cpp
#include "../../tools/artist126/hub/paired/sender/pair_command.inc"
~~~

If the candidate already implements the same local command and output, omit the include.
Record the build revision and any verification overlay with the trial. Keep this include
out of shipping builds. It calls Link::enable_pairing with the normal saved scene context.
No socket command invokes it. An ordinary build without the hook fails closed.

## Native trial under a Hub reservation

Use a fresh standalone trial directory outside all projects and Git repositories.
Put the receiver in a sibling directory of sender. Set ROOM126_SLOT_END to the
granted end as ISO 8601 with UTC offset. The watchdog stops the sender five seconds
before that time. Bound the receiver separately within the same grant.

~~~python
import sys
sys.path.insert(0, str(checkout / "tools/artist126/hub/paired/sender"))
import pairbase

with pairbase.start(trial / "sender", exe, frames=30000) as info:
    # Receiver-specific code supplies this callback and checks its native evidence.
    capture_protected_room(info)
    pairbase.check(info)
receipt = pairbase.verify(trial / "sender", exe)
~~~

Use an absolute executable path. The fixed commands open room.scene, wait for
Blockout, enable identity, start on port zero and run `livelink pair enable`.
The helper matches the flushed PAIR126 line to the saved scene marker and
standalone revision scope. It checks the process ID and port in private discovery.
Use connect.json only inside the context. It contains v=1, run (UUID hex),
sender (PID), port, project, branch, scene, pair126 (slash-separated scope)
and expected mode protect. Set the receiver pairing locally before connecting
to 127.0.0.1. Avoid automatic discovery. Wait for capture while the sender is
alive, then leave the context promptly. Adjust frames on a fresh trial if needed.

A clean exit adds exit, frames and SHA-256 input hashes in receipt.json.
Keep original paths and sender.log. Verification checks local consistency and
fixture bytes. These files are unsigned. Independently compare the receiver's
run and scope, sync126 mode, complete inventory126, epoch, peer, session and
ready response. The sender receipt alone proves neither a connected receiver
nor persistence. Use separate offline receiver fixtures and explicit local
authorization for destructive tests. Never request destructive changes over
the live connection. Preserve failed trials for diagnosis.
