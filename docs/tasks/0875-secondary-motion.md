# 0875: Multiple rigs and secondary motion

- **Status:** in review
- **Authorization:** owner-approved Studio plan through the Hub
- **Requirements:** R-13
- **Decisions:** ADR 0201
- **Implementation:** assigned worker, independent review and joined verification through the Hub
- **PR:** #549

## Goal
Keep hair and jiggle chains independent and stable under motion and time changes.

## Scope
Spring chain stepping, capsule lifetime, separation and references. Exclude replacement solvers and new import formats.

## Likely files
- src/scene/spring_bones.cpp, autophysics.cpp, ragdoll.cpp and related physics owners
- tests/test_physics.cpp, tests/test_assets.cpp

## Acceptance criteria
1. Run four, five and eight independent colliding armatures through strand separation. Record sanitizer outcomes before any lifetime change.
2. Exercise damping, segment lengths, jitter, teleport, stopped and scrubbed states, imported-style references, soft tissue and 30/60/120 Hz with a hitch under ADR 0201.
3. Existing physics and editor groups and stress cases remain clean.

## Tests and checks to run
- Hub runs filter 0875 then physics, animation and editor groups on Windows and Linux with and without Jolt, full CI per ADR 0134.
- Hub runs editor and physics stress. Keep sanitizer cases separate from timings.

## Risks and edge cases
Retained pointers, cached references, rest pose mutation and nonfinite state.

## Documentation to update
- ADR 0201, changelog fragment per ADR 0123, evidence in this spec. Hub owns decision index.

## Evidence and fixture limits

- The armature collection in src/scene/spring_bones.cpp step_springs passes capsule references through step_chain into separate_strands. The independent cases in tests/test_physics.cpp multi_rig use a shoulder across two hair tips per rig, checking the stored contacts after separation. Baseline source b515c74b. Original sanitizer fixtures 17149859.
- The matched-time case samples every 100 ms for five seconds. The hip moves 0.3 m during the first second. The hitch replaces exactly 100 ms at t=0.3 s. The reset case explicitly reapplies bone rest rotations before resetting state, as a scrub would. The jiggle fixture measures last-bone volume and stretch in write_soft_scale.
- tests/test_assets.cpp imports the generated forked PMX through instantiate_import twice, steps the scene and verifies three spring owners on each character before and after native serialization. See src/scene/import.cpp bind_import_skins and src/scene/spring_bones.cpp chain_armature. Existing spring editor cases cover Apply and Remove with Undo.

## Outcome
Independent review approved the original fixtures through 0bcf0ec7 and corrected storage in b93a508f. The first setup stopped before compilation at a Windows Git worktree pointer. The completed comparison used separate source copies from the two revisions, with both source blob hashes checked against Git. The fixtures were identical.

| WSL Linux AddressSanitizer | Four rigs | Five rigs | Eight rigs |
| --- | --- | --- | --- |
| Original f54d8744 | 300 passed | Heap use after free | Heap use after free |
| Corrected b93a508f | 300 passed | 375 passed | 600 passed |

Both original failures report the same lifetime error. The reserve at src/scene/spring_bones.cpp:896 allocated the armature list. Its growth at line 913 freed the old vector objects. The collision pass read a retired object in push_out_of_capsules at line 212 via separate_strands at line 865 and step_springs at line 918.

The comparative build instrumented only src/scene/spring_bones.cpp and tests/test_physics.cpp with -O1 -g1 -fsanitize=address -fno-omit-frame-pointer and linked against the same remaining Linux release objects. Each physics filter ran in its own process with leak detection disabled. All 1,275 corrected checks passed without an AddressSanitizer report. This result covers the three colliding rig cases only. The timed, jiggle, PMX and wider groups require separate evidence.

Local receipt at C:/blab/asan875-check/ includes host.sh, guest.sh, run.log and separate {f54d8744,b93a508f}-{four,five,eight}.log files. The WSL build lock was released.

### Correction
In src/scene/spring_bones.cpp step_springs, each loop iteration can append at most one armature. Reserve that upper bound before exposing any references. This preserves the vector objects borrowed by ChainStep::caps through separate_strands, including the fifth and later armatures. The allocation can exceed the actual number of bodies on a rig with many hair chains. No solver parameters or serialized fields change.

### Joined verification

The 1.2.2 draft takes the motion work from 129319b1 separately from the already integrated 0876 fixtures. ADR 0201 retains the original secondary motion thresholds. Independent review confirmed the reserve bound and prompted two stronger checks. A PMX chain must resolve to an actual armature within the imported character. The scrub case now leaves the hip in place and checks that reset clears the tip history, so a large teleport cannot hide a missed reset.

In the joined release builds all 12,088 focused physics checks and 30 imported-character checks passed on full Windows, reduced Windows and reduced Linux. The largest matched tip difference in the full Windows run was 0.47 mm. The physics groups passed 20,216, 12,422 and 12,422 checks respectively. Animation passed 12,401, 12,397 and 12,401 checks. The Windows quick stress runs for physics and editor_ui exited successfully. The 100-chain checks covered both three- and ten-bone strands. These shared-host runs do not establish comparative performance. The sanitizer evidence above is historical. Hosted checks on the joined revision are separate.

Editor checks passed 5,705 on full Windows, 5,677 on reduced Windows and 5,696 on reduced Linux. The first Linux run lacked manual and book fixtures, causing 22 failures across two documentation tests. The same executable passed from the complete checkout with fresh scratch data. All 96 tooling tests passed on Windows and Linux.
