# Return edit and recovery acceptance

From the repository root run the following in a private scratch checkout.

    python -B -m unittest discover -s tools/ll125/conflicts
    python -B tools/ll125/conflicts/check.py export observations
    python -B tools/ll125/conflicts/check.py check observations/unity1.json

Export requires a new directory. Check each of unity1, ue1, godot1 and blender1
separately. JSONL contains logical 1069 proposals in template order, skipping
null packets. Split by case before replay. These are **not** transport frames.
Use negotiated bindings and capture each direction and connection separately
with the 1127 lab where applicable. Preserve raw packets, diagnostics, frames,
project diffs, exact revisions, versions, profile and fixture hashes with the
completed forms. The checker validates transcribed observations only. No form
alone proves that an editor ran.

## Isolated setup

On Windows use py -3 in place of python. Reset both project copies and receipts before every case. Use house with
v1/house/room/i1/ keys wall and lamp at local x=0, identity rotation and unit
scale, and an empty sibling room2. Start at revision 7 including both transform
bases, next sequence 9 per peer. Set Review with edits=1 unless specified.
Retain a sentinel unmanaged asset, unrelated project and local override.
Measure local x in Blendity metres (Unreal Y in cm divided by 100). For each
non-null packet reproduce its destination edit and verify the observed logical
packet against the template, replacing it with the actual decoded fields.
For single-field adapters such as Blender, explicitly bind each grant after import. Use the inbox harness to inject unsupported native gestures or controlled
races if necessary and label those results separately from live coverage.
Never count an unavailable path as a pass.

## Actions in template order

- alternate — Stage two proposals before either commits. The rival is the
  next peer in the list above, wrapping to the first. Approve both primary
  rows at once, then attempt the rival edit and dismiss its conflict.
  Undo once. Move wall at source to 3 and wait for sync. Race again with
  both peers on base 10, approving primary first. Undo once.
- recovery — Commit both rows, withhold the acknowledgement, crash the
  isolated Blendity process after durable commit, reopen from disk and reconnect.
  Retry the original logical packet with the same identity and sequence.
- independent — Move wall at source to 3. Approve lamp on its unchanged base.
- decline — Reject both rows together.
- locked — Lock lamp after staging and approve the entire batch.
- keyframe — Protect wall with a locked animation key at x=0 and attempt
  approval. Compare key data and evaluation before and after.
- deleted_parent — Queue the rename and reparent, delete room2 at source
  (revision 8), then try approval. Neither rename nor reparent may land.
- local_override, legacy, stop — Move wall locally to 1 with an override,
  a receive-only 1.2.4 connection or reverse sync stopped respectively.
- unsupported_topology — Change topology locally without moving wall.
  No return packet in these last four cases.

## Observations

Fill every null observation after draining traffic through two more export
ticks. Keep packet null when absent. Count all unsolicited return writes,
including imported changes sent back to their origin, in echoes. Record
extra packets, extra Undo operations, rival mutations on rejection, changes
to keys, names, parents, topology, overrides, unmanaged assets or unrelated
projects in unexpected_changes as strings (empty list if none). Compare
against snapshots just after the deliberate stimuli and before decisions.
Record source and primary destination as integer [wall x, lamp x] pairs,
revision as the source scene revision and writes as individual source
transform writes during this step, including local source moves and Undo.

Use result applied for successful commits, conflict for stale refusal,
restored for Undo or disk recovery, synced for source propagation, duplicate
for replay refusal or a cached receipt, rejected for explicit decline,
blocked for authoring or validation refusal and suppressed for no send.
These are observed outcomes, independent of wire status spelling.
