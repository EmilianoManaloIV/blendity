# Offline Live Link replay

Run from the repository root with Python 3.9+ (Windows can use py -3).

    python -B tools/ll125/replay/test_lab.py
    python -B tools/ll125/replay/lab.py export new-directory
    python -B tools/ll125/replay/lab.py compare new-directory/page.bin new-directory/corrupt-page.bin

Export refuses existing paths. The last command should exit 2 at frame 0. Compare
uses exact recorded bytes, including session IDs and field order. Use it on
copies of the same recording. Keep inputs small, trusted and in memory.

Each S-to-R.client is a Unity-style first line to send to S. Its .bin is
reference server traffic for receiver R, built from tests/fixtures/livelink_stream.bin
at 439a18a3. The versions label simulated combinations. Only the new pair
adds a 1063 announcement after hello. busy.bin shows readiness denied.
These are fixed examples. For late negotiation allow the announcement after sync.

Feed each file separately with lab.replay(data, widths=(1, 7, 2, 31)).
The production Blender Stream reads frames. Drain the iterator through EOF
to detect truncation. For engine probes use the same cycling byte counts,
discard unfinished bytes on disconnect and restart at hello. Compare decoded
legacy frames and attachment bytes before checking engine state.

The remaining .bin files are isolated fragments. Inject late-page and
deleted-owner into a clean probe with no existing object 7. Expect no
pending assignment after drop or delete even when page and bind repeat.
interrupted ends one byte short. bad-json must fail. corrupt-page is still
valid framing and requires the known reference to detect a changed byte.
The test oracle checks pending bindings only. No baked mesh or native
assignment is implied. For joined acceptance preserve a local override,
verify fresh sync after disconnect in each application and check it after
save/reopen separately. Record real sender, bridge revisions and input hashes.
