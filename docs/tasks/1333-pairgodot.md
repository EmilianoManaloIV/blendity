# 1333 Godot paired room verification

- **Status:** in review
- **Authorization:** Hub 1333 on f0e27e882 under approved 1.2.6 tasks 033–040 and 097
- **Decisions:** no product or protocol changes
- **PR:** Hub integration pending

## Goal and scope
Exercise the production Godot receiver against paired room data and capture its native evidence.
Own tools/artist126/hub/paired/godot, tests/artist126/pairgodot, this spec and fragment only.
Use 1317 native fixtures, room isolation and 1331 sender contract. No engine execution in this round.

## Acceptance
1. Stage only fresh disposable projects with isolated profiles. Require explicit local fixture authority for removal and confirmation. No network authorization, automatic expiry or live projects.
2. Check native inventory and scoped ready, explicit removal, separate reverse confirmation and matching cancellation. Preserve source until independently approved.
3. Verify local Restore and Unlink on replay, retained edits and shared references, interrupted Recovery and persistence after native scene reload.
4. Provide reproducible stage, run and fail-closed verify instructions. Test offline with positive and negative evidence, run fragment and whitespace checks. Leave actual native and joint acceptance to Hub.

## References
C:/blab/p126/brief.md, samples/reconcile.md, returns/catalogqa.md,
tools/artist126/hub/catalog/README.md, bridges/godot/project_catalog_test.gd and project_sync_test.gd.

## Evidence
Fresh test engineer derived seven offline controls from this spec. Synthetic logs, staged copies,
mocked launches and sender verification. Missing removal evidence and unchecked sender outcomes
were caught and corrected. Run py -B -m unittest discover -s tests/artist126/pairgodot -v.
See samples/pairbase.md v1 for sender lifecycle and tools/artist126/hub/paired/godot/README.md
for the native procedure. Live traffic is protected only. Expiry runs only as an explicitly
authorized local fixture case. No live source decision or native acceptance claimed.
