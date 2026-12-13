## 2026-12-03 (round 658): Play views follow the current rig drag

**Asked:** Show the current IK or FK movement in Play while the posed rig drives its springs.

**Changed (task 0658, ADR 0158)**
- Sample the held Scene gizmo after scene update and locomotion. Solve the constraints and step springs before drawing any view of that pose.
- Use the interaction window's input and viewport for the held gesture, including a detached Scene window.
- Include detached input received during frame pacing, preserve the release position and snapping state, and cancel a captured Win32 drag if Windows transfers capture.

**Checked:** The focused runs verified current-frame IK and FK, one spring step, and current rendered pose in docked and detached views. Native Win32 tests covered capture transfer and input dispatched during frame pacing. The 16.67 ms target remains open in the dense rigs.

<!-- docs/ARCHITECTURE.md -->
append:
## Round 658: held rig gizmos in Play

The interaction window prepares its held IK or FK movement before the shared pose solve and spring step. The Scene draw path consumes that movement and handles drag lifecycle. See [ADR 0158](decisions/0158-play-pose-before-views.md).

<!-- docs/PERFORMANCE.md -->
append:
## Round 658: Play frame order during a rig drag

The ordinary editor loop presented 600 sampled movement frames with physics active. Cadence exceeded 16.67 ms in 5 of 120 intervals for Shinano alone and 120 of 480 in SideRail. See [task 0658](tasks/0658-play-pose-order.md) for the fixture and native same-frame check.
