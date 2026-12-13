# 0658: Solve the Play pose from the current IK or FK movement

- **Status:** in review
- **Authorization:** Owner explicitly approved task 0658 and ADR 0158 in the Hub.
- **Requirements:** R-13, Q-04, Q-07
- **Decisions:** ADR 0158, updating the Play portion of ADR 0126.
- **Implementation:** Hub for the editor frame order. Independent test engineer and reviewer.
- **PR:** Pending.

## Goal

When a user moves an IK or FK gizmo in Play, every view shows the rig and spring motion for that movement in the same frame. Maintain the 60 fps target under the dense physics workload in task 0657.

## Scope

- In: the held Scene gizmo for IK targets and poles, FK controls and driven bone rotation, the constraint and spring step order, main and detached Scene windows, and existing Stop and Undo behavior.
- Out: new physics algorithms, change to model data, and unrelated input tools.

## Likely files

- `src/editor/editor.cpp`, `editor.h`, `editor_windows.cpp` and `scene_view.cpp` for movement ownership, frame order and drawing.
- `src/platform/platform_win32.cpp` for involuntary mouse capture loss, which currently clears only native button bookkeeping.
- `tests/test_editor.cpp` and `tests/test_physics.cpp` for deterministic interaction checks.
- `changelog.d/0658-play-pose-order.md` and the ADR index.

## Acceptance criteria

1. Real pointer movements update the IK target or FK control before the frame's pose solve. A reference given the same input at the same simulated time agrees with the driven limb and spring tip. Compare a reachable IK target and a pole, plus a distinct FK controller.
2. The spring clock advances exactly once per Play frame. Scene and Game render the same current pose with both docked and detached Scene views. Input release, focus loss, pointer capture, resize and changed layout use the existing interaction owner. Preserve a completed release if focus leaves later in the batch. Only text and Backspace received through that release may change the finishing gesture.
3. Stop restores the pre-Play pose with no additional drag undo entry. The equivalent Edit-mode gesture still has one undo step and its existing pose.
4. Repeat the physics-enabled Shinano and SideRail drags in the ordinary editor loop. Verify freshness alongside frame times and report any interval over 16.67 ms.

## Tests and checks to run

- Reproduce from the fixed-clock scratch probe and require that the equivalent focused regression fails on the original tree and passes on the candidate.
- Exercise ordinary Win32 mouse release and stolen native capture through the platform adapter. Verify that involuntary loss cancels the physical buttons still held.
- Run editor, animation and physics groups on Windows and Linux, and relevant posing stress in the reserved timing window. Review both single and detached views. Full unit CI follows on the reviewable candidate.

## Risks and edge cases

Play runs scene updates and locomotion before constraints. The current Scene tool applies the mouse movement later, during view drawing. A second solve in that view could update the limb after an earlier Game view drew and would leave springs on an earlier transform. Preserve camera projection, input ownership, and simulation timing. Handle misses and pointer-capture cancellation without applying an extra movement.

## Documentation to update

- ADR 0158 and the decision index, round changelog fragment and measured evidence following the project templates.

## Outcome

Stock fixed-clock probe: 24 distinct IK movements travelled 0.486 m. In Play, 24 spring steps coincided with 24 frames whose hand moved after an independent reference solve, with a 31.913 mm maximum difference. Edit had zero late frames. Stop and Undo both restored the target, with zero and one drag undo entries respectively. Source evidence: `src/editor/editor.cpp` (Play solve and spring step), `src/editor/scene_view.cpp` (gizmo and Play guard), `src/editor/editor_windows.cpp` (detached input), and `D:/Blendity-agent-scratch/0657/pose-lag-no-clip.log`.

The stacked candidate passed all 302 focused assertions on Windows MSVC 14.51 and dependency-free Linux. The editor, animation and physics groups passed 9,867 checks on Windows and 9,801 on Linux. The same focused tests linked against the pre-fix Linux sources failed 99 of 302 assertions, and the Edit drag and Undo case still passed (`D:/Blendity-agent-scratch/0657/0658-negative-test.log`). A native Win32 capture probe verified an uncanceled ordinary release and real capture transfer with the left and right buttons held. A separate private-desktop probe injected a native detached pointer move during a positive ordinary frame-pacer wait. The same upcoming frame consumed it, solved the limb within 0.001 mm of the new target and stepped the spring once at its current parent anchor. That probe deliberately used a 20 fps cap to leave room for injection. It verifies ordering.

Independent review approved the source after the three input findings were fixed. The final source also preserves a completed release before later focus loss and takes numeric input only through that release. These two cases have their own regressions in `tests/test_editor.cpp`.

Native capture: `D:/Blendity-agent-scratch/0657/0658-native-capture/capture.log`. Native pace: `D:/Blendity-agent-scratch/0657/0658-native-capture/detached-pace-103d0f5894e7410ca17fd308549f4c9a`. Focused logs: `D:/Blendity-agent-scratch/0657/0658-windows-8bff36f0121742a991873d29992d7841/focused/stdout.log` and `D:/Blendity-agent-scratch/0657/0658-linux.evTWfy/focused/stdout.log`.

The ordinary editor loop presented all 600 sampled movement frames in ten warmed runs with 57 spring chains processed on each movement. Standalone Shinano exceeded 16.67 ms in 5 of 120 intervals (20.18 ms maximum). Shinano in SideRail exceeded it in 120 of 480 (28.20 ms maximum). The benchmarked source preceded the two final same-batch release fixes. Its held motion did not send those events. The cap was 120 fps to expose available cadence. The same timed reservation finished Linux quick posing stress in 30.8 seconds, with all reported posing targets met and zero timing-window taint lines. See `D:/Blendity-agent-scratch/0657/0658-live-attribution/summary.json`, `D:/Blendity-agent-scratch/0657/0658-posing.WCk6s2/stress.log` and `C:/blab/0658-live-and-overlap.log`.

Final candidate: all 330 focused assertions passed on dependency-free Windows. The local editor, animation and physics groups passed 9,838 checks on dependency-free Windows, 9,895 with the Windows Blender libraries and 9,852 on dependency-free Linux. The final independent re-review approved both event-order fixes. Test builds used the existing `check` and `all` targets to build each Windows variant in one compile.

The documented `test_coverage_map.py --check` gate passed all 398 required entries. The chain also calls `--check --widgets`, which reports the same pre-existing 173 uncovered widget labels out of 210 on the parent and the candidate. The exact widget inventory and uncovered sets matched. The other chain audits passed, including the checks for documentation citations and command inventory. Evidence: `D:/Blendity-agent-scratch/0657/0658-final-chain/` and `logs/coverage-baseline-comparison.json` there.
