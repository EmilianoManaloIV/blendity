# 1538: Verify and hand off

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task Q8 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Verify and hand off as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for Q8 is the behavior below. Dependencies include Q7.
- Exclude publication, deployment and unrelated changes.

## Likely files
- tools/verification/smoke127_windows.py and tests/test_smoke127_windows.py. Q7 owns distribution changes and rollback. C5 owns the room fixture. Hub owns integration and native execution.

## Acceptance criteria
1. Launch through the final path in an isolated project. Test Hub startup, direct opening, Full, Lite, and all four bridge descriptors. Confirm preserved file hashes. On failure restore and verify the previous payload. Report paths and remaining limitations.
2. Preserve existing project data and unaffected behavior.
3. Hub-approved repair following independent testing. Recheck the entire Q7 candidate inventory immediately before each launch. If an earlier launch changes Lite, stop before any further launch and verify recovery.

## Tests and checks to run
Use disposable Q7 deployments and C5 rooms. Check both final executable paths, Lite override, isolated environment, ordinary Hub and direct room titles, clean exit, bridge versions and full before/after inventories including custom files. Exercise stale inputs, failed startup, changed files and recovery verification failures. Native runs require Hub scheduling and a joined Windows payload. No geometry or C++ changes.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1538-q8-verify-and-hand-off.md

## Outcome
Implemented in tools/verification/smoke127_windows.py. From the joined tree use Python 3.11 or later and run `py -B tools/verification/smoke127_windows.py TARGET RECOVERY NEW_SCRATCH` on an interactive Windows desktop. Use the Q7 target and matching fresh recovery folder, plus a new directory outside both. Read JSON on stdout. Invalid inputs stop before verification. A failed check returns nonzero even after recovery. A restore error requires Hub investigation. Keep the Q7 receipt and scratch launch logs.

The script checks the Q7 inventory against receipt.json before each launch and after the last exit, reads descriptor versions through tools/artist126/installer/rehearse.py and observes the child PID's visible window title and exit. U1 hub_shell.cpp run_prompt creates Blendity Hub. H1 startup::route and H8 resolve_target handle the C5 room with explicit project and scene. Editor::scene_display_name and the frame title in src/editor/editor.cpp identify the loaded scene. src/core/launch.cpp hand_over honors --no-libs.

On base 5e67f8624 with Q7 and C5 producer directories on PYTHONPATH, `py -B tests/test_smoke127_windows.py -v` passed 12 tests and `py -B tools/dev/changelog.py check` passed. Scratch Q7 swaps and hash verification used real files. Child processes, window observations and the running-editor guard were simulated. Joined native launches, engine loading and final-path hashes remain unverified. No install, build or publication by Q8.
