# 1688 Sequencer tracks and triggers in short docks
- **Status:** in review
- **Authorization:** Owner requested mouse-first application audit, repairs and local update. Local only. Follow 1650.
## Acceptance
In the installed Full Animation workspace, recorded two Position keys on Utah Teapot, switched to Sequencer, created three tracks, dragged the clip from Project onto Track 1 and trimmed its end from 60 to 40. At 535 px wide with about 267 px below tabs, four triggers hid Add Trigger and two tracks. Wheel did nothing. A taller dock revealed the button, but code caps the trigger area at six rows including header and Add. Preserve all tracks, allow scrolling to all trigger rows and Add even after five or more, including editing and removal. Maintain existing wide layout where it fits. Keep controls, clip drag and drop, ruler input and scrolling inside their visible panel, and avoid capturing input from neighboring tabs. No new serialized state. Test actual mouse/wheel with multiple tracks and at least six triggers.
## Ownership
|Role|Files|
|---|---|
|Implementer|src/editor/sequencer_window.cpp, tests/test_hci.cpp, this spec, changelog.d/1688-sequencer.md|
|Independent acceptance then review|test_hci.cpp if needed then read only|
|Hub|builds, desktop tests, evidence, installation|
Disjoint from read-only geometry investigation. Hub owns all builds. Use existing UI scroll or equivalent, no header changes.

## Implementation
The fixed toolbar remains above one scroll area for the ruler, tracks, settings and triggers. The content height accounts for every track and trigger and retains extra track space when available. The trigger list no longer stops after four rows. Adding a trigger advances the scroll offset when needed to keep Add Trigger visible. Drop rectangles intersect the visible canvas clip. A clip drag released outside the visible lanes is cancelled.

The test in tests/test_hci.cpp opens the Animation layout at 1024 × 640, adds a track, drops a clip, scrolls with the wheel and clicks Add Trigger six times. It changes the sixth key, removes its trigger, checks that outside drops are refused and returns to the ruler. See ADR 0030 for the sequence asset and ADR 0145 for keyboard focus. The hub owns the builds, test runs, desktop replay and deployment.

The track reorder follow-up preserves earlier rows for slot numbering even when their names are above the visible area. The mouse test scrolls past Track 1, tries a release outside the pane, then drags Track 3 before Track 2. Track 1 keeps its clip and position.

## Desktop audit before repair
Windows Full BA42E30B, disposable Mouse1688/Arcade. Double-clicked Utah Teapot and chose Animation layout, Create > Add Property > Position. Recording a Y gizmo drag at frame 30 created a key at 0.57245928 m. Curves and Inspector at 15 showed 0.286 m. Docked Project beside Inspector so Assets/Animations/Utah Teapot.anim could be dragged into Sequencer. Trimmed the right edge from 60 to 40. Preview at frame 30 showed Y 0.572 m. Stopping restored Y 0. At width 535 with the selected clip, four triggers pushed Add Trigger out of the default-height panel. Expanding vertically restored the control. Saved and reopened, showing all three tracks, four keys and clip ending at 40. Files under C:/bdwork/Mouse1688/Arcade/Assets/Animations.

## Combined verification
Windows 1.2.7 Full passed 533 focused checks and Lite passed 530. The 36 Sequencer mouse checks include a sixth trigger and partially scrolled track drag. Board coverage includes 24 paper checks and 5 window checks. Seven WSL filters passed, including the clip drag and trigger key tests. Evidence in local-build/verification/audit1650/*-board89.log and linux*-1689.log. Both independent reviews approved. Physical desktop replay on the candidate confirmed the saved scene drawing returned. A first candidate window disappeared before restore, cause unknown. A fresh launch exited normally. The desktop was in use so post-fix manual verification of repeated Add Trigger clicks and Board file counts remains pending. No native engine changes.

## Installed replay
Installed Full 4D85969C, Mouse1689 Arcade. At 535 px width, scrolled once, clicked Add Trigger three times without rescrolling and saved. SampleScene Sequence.seq contains seven triggers.
