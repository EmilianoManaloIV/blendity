# 1390: Cross-check the four volume producers against the journal reader

- **Status:** in review
- **Authorization:** Hub assignment for owner-approved #555 after audit83b1
- **Requirements:** Q-03
- **Decisions:** no change
- **Implementation:** journal1386-fix on 83b11b1ad
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal and scope

Catch the Unity legacy/effects token failure and missing Godot baseline
sessions before a disposable four-editor launch. Add a new focused Python
test module only, plus the task and fragment. Preserve producers, frozen
checks, journals, sealed stages and all private inputs. No editor or build.

## Acceptance

1. Drive the real supplement schedule, plan writer and serialization into
   wall including offline reuse, controls, legacy and effects. Check token,
   restart, phase and generation agreement with the reader and actual
   Blender and Unreal consumers. Never construct a substitute plan.
2. Exercise the joined Unity fix and check Godot baseline transport wiring
   for Mixed and Freight. Prove both regressions fail at the old pin, then
   rerun against the companion fixes. Separate CPU source checks from
   native proof. Coordinate integration with 1387 and 1388.
3. Provide a read-only check of real run receipts for every engine, including
   baseline handshakes, raw evidence, closure, new generation and offline wall.
   Use existing strict readers. Reject missing/incorrect evidence and keep
   qualification gaps visible. No manufacturing successful native observations.
4. Run focused CPU checks, independent test and review, and send the joined
   command, limitations and exact candidate to Hub and 1135 before fresh staging.

## Verification

Run from the joined checkout with PowerShell 7 available.

~~~powershell
py -3 -B tools/ll125/volumes/test_journal_integration.py
py -3 -B tools/ll125/volumes/test_journal_integration.py --wire-run ARCHIVE_RUN
py -3 -B tools/ll125/volumes/test_journal_integration.py --run NEW_RUN --revision FULL_SHA
~~~

83b11b1ad reproduced both wiring failures. Temporary join with 1387
0f1f9f748 and 1388 5fe52fefe passed 3 integration, 7 supplement, 8 Godot
and 1 Unity checks. Archived 470b streams matched 23 and 246 owners.
The archive lacks the new journals and correctly fails receipt inspection.
The first two commands need no native launch. The third requires a stopped,
complete supplemental run including offline wall. Its scope is transport and
persistence. Keep journal.py and check.py as separate mandatory gates. No
native acceptance, stage edits or geometry stress changes.
