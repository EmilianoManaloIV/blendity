# 1396: Replay receiver synchronization evidence after capture

- **Status:** in review
- **Authorization:** Hub assignment for #555 after auditfcf7
- **Requirements:** Q-03
- **Decisions:** unchanged
- **Implementation:** proof1396 on fcf790668
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal and scope

Reject contradictory raw and declared Blender and Unreal synchronization in
the offline 1390 transport check. Only disposable verification and CPU tests.
No sender, receiver, stage, bridge or original qualification gate changes.

## Acceptance

1. Require every online sessions tick for both peers, including later
   checkpoints and both reconnect generations. Compare the correct raw
   sidecar, native identity and per-generation handshake. Keep all other
   handshakes, fixture, wall, journal and frozen checker requirements.
2. Decode actual blender.wire and blender-2.wire incrementally through each
   receipt byte boundary. Verify complete ordered sync, message counts,
   nonempty sorted owner inventory, generation and offer. Reject missing,
   truncated, regressing or contradictory evidence, including zero counts
   and no owners despite syncEnd. Do not use a later sync to prove an earlier one.
3. Independently parse UE ue-sync.txt in order. Bind each observed cumulative
   prefix to generation, port, positive message count and native step and
   transport state. Check ue-closed.txt for actual generation-one loss and
   distinct reconnect identity. Reject missing or stale records, zero messages,
   empty sync lists, invalid chronology, extra or contradictory evidence.
4. Preserve --run, --wire-run and separate journal.py and check.py gates.
   Run positive and negative CPU controls, including historical raw replay
   where available. No credit for native runs from doubles or old captures.
   Send read-only verification commands and limitations to 1135 and 1141.

## Checks

~~~powershell
py -3 -B tests/test_sync_proof1396.py -v
py -3 -B tools/ll125/volumes/test_journal_integration.py --wire-run ARCHIVE_RUN
py -3 -B tools/ll125/volumes/test_journal_integration.py --run RUN --revision CAPTURE_SHA
~~~

Run the third command only after writers stop using the original run directory
and capture revision. Keep journal.py and check.py separate. A transport
pass cannot establish application outcomes or permission to export.

Nine independent CPU tests plus stale refresh and duplicate native stamp
controls cover reconnect, prefix and contradiction cases.
Existing Blender and Unreal probe controls, volume reader, supplement and
integration tests passed. Historical 470b Mixed and Freight Blender and Godot
streams replayed with 23 and 246 owners. Blender sync boundaries at 26741
and 867288 bytes passed, and truncating each by one byte failed. CPU probes
exercised six Blender checkpoints and Unreal cumulative logs. Fresh native
receipts, including Unreal socket loss, remain unverified. No stress changes.
