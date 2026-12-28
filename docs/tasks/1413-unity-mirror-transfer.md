# 1413: Unpaired Unity mirrored checker transfer

- **Status:** in review
- **Authorization:** Hub 1.2.6 assignment 1413, mirror1407 and review1407
- **Decisions:** none
- **Implementation:** transfer1413
- **PR:** Hub integration pending

## Scope
Use tests/ll125/test_1073.cpp and tools/artist126/hub/transfer1413 plus focused
tests/artist126/transfer1413, this spec and fragment. Reuse the 1407 checker,
Link worker, negotiated AssetAdapter and TransferQueue. No product API changes.
Stage a disposable embedded Unity package with a test-only observer. Route
actual Unity hello and receipts to the focused sender through a loopback relay.
The fixture supplies deterministic object, mesh envelope and page/bind framing.

## Acceptance
1. Require unpaired ready assets, ack and transport. Reject missing evidence,
   silent skips, foreign sessions and unsuccessful test exits. Keep production
   readiness, ownership, exact comparison and budget gates intact.
2. Independently exercise asset-first and ordinary-first on one mirrored
   single-slot quad. Require an applied receipt without retry, the same owned
   persistent mesh and GUID, exact six-way split indices, positions, normals,
   UV0, opposite tangent handedness in sender data and correct supplemental UV2.
   Distinguish seam preservation from native tangent-channel import.
3. Deliberately change resident geometry, require rejection without overwrite,
   restore only the fixture edit and require one fresh successful retry.
   Check duplicate/stale receipts and no additional sends after acknowledgement.
4. Check offline orchestration and negative cases, receiver reference compiles
   and focused C++ syntax where available. Document exact commands, evidence,
   isolation and minimum slot. No broad builds, editor runs or publication here.
   Hub owns joined executable and native testing. No geometry kernel changes.
