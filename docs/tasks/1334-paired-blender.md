# 1334 Blender paired room verification

In review. Hub assignment for approved 1.2.6 items 033–040 and 097 on f0e27e882.
Round 1328 exercised the dispatcher with doubles. Add evidence of real Blender data and
reload under tools/artist126/hub/paired/blender. No product or protocol changes.

* Stage a new isolated workspace, require an explicit local disposable-action flag,
  factory background startup and a bounded Hub slot. Never open an input project.
* Check pairbase's protected room via production loopback Link and catalog v1 ready.
  In a separate process without network use 1318's packet sequence and room GLB,
  real Mirror, Applier, Session and catalog actions. Reject incomplete inventory,
  recover with complete replay, retain changed data and independent users, verify
  Restore and Unlink, decline then confirm reverse and cancel with matching context.
  Save and reopen newly created blends and compare native state across reload.
* Document stage/run/verify, separate live and local evidence and fail closed on
  missing, mismatched or incomplete results. Offline Python controls in
  tests/artist126/pairblender for authorization, evidence and failure cases.
  Hub alone runs native checks. Source confirmation, GUI and expiry out of scope.

## Evidence

Windows offline unittest discovery passed 6 controls in tests/artist126/pairblender,
21 tests in tests/artist126/catalogblender and 20 in tools/artist126/hub/room_blender.
An additional dispatcher smoke with 1318 doubles exercised interruption, Restore,
Unlink and reverse/cancel. Real RNA, save/reopen, sender and socket behavior await
Hub verification with 1331 per tools/artist126/hub/paired/blender/README.md.
