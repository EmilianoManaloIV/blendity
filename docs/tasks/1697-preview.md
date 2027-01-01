# 1697 Keep preview poses out of Live Link and the Sequencer save indicator
- **Status:** in review
- **Authorization:** Owner approved local audit and fixes including saved-only Live Link.
- **Requirements:** Q-05
- **Decisions:** Keep save-only synchronization
- **Implementation:** Implementer
- **PR:** withheld

## Goal
Prevent a clean Animation or Sequencer preview from seeding Live Link. Make Sequencer Preview preserve saved status like 1696.

## Scope
|Owner|Files|
|---|---|
|Implementation|src/editor/livelink_window.cpp, src/editor/sequencer_window.cpp, tests/test_link_history_session.cpp, this spec and changelog.d/1697-preview.md|
|Hub|build and UI|

Consumes 1696. No data model changes.

## Acceptance criteria
1. While previewing, the first Live Link snapshot reads the saved pose even on a clean scene. Test saved vs preview poses through the real editor predicate. Keep ordinary clean fast path.
2. Sequencer Preview start, scrub and stop do not dirty a saved scene. Preserve real edits and existing dirty state, restore original pose. Use mouse events where available.
3. No new syncs or automatic saves.

## Tests
1697 named tests, related playback and initial pairing tests. Scratch project only.

## Documentation to update
Round fragment and evidence.

## Outcome
Editor::livelink_tick in src/editor/livelink_window.cpp checks both previews before cloning the live scene. Editor::seq_apply and Editor::seq_set_preview in src/editor/sequencer_window.cpp request a redraw. Editor::seq_edit still marks actual edits. The two 1697 tests in tests/test_link_history_session.cpp use mouse clicks and a local client to compare the saved X position with the preview pose and inspect the scene file. The hub owns builds, test runs and desktop replay.
Windows Full (2261 checks), Lite (2260 checks) and WSL Linux passed eight filtered runs in verification/audit1650/*97.log. First loopback packet confirmed saved pose while previewing and scene bytes were unchanged after stopping. Does not establish native engine behavior or absence of later redundant packets.
Independent review98 approved. Final combined verification in local-build/verification/audit1650/*98.log passed all eight filters on Full (2254 checks), Lite (2253) and WSL Linux. Focused results only.
Installed Full, Mouse1696/Arcade. Both Animation and Sequencer Preview showed Y=0.572 at frame 30, restored Y=0 on exit, kept the title clean and closed without prompting. Scene SHA256 unchanged A77EB3E1EEA02FBB96DD587E8AA0AF1852DF8E12A5ADA24F7DC299CF9AED807F.

## Native Unity follow-up
Mouse1699 Arcade copy, installed Full 573904ADE6D8, VRCDecal1649 Unity 2022.3.22f1 empty Untitled scene. Started the sender by mouse during Sequencer Preview at frame 30 (Utah Teapot Y 0.572). Connected on loopback 40199. Unity Inspector showed link id 4, Utah Teapot mesh and Transform Y 0. The counter rose from 61 messages at 10/15 meshes to 78 at 15/15 with 21 objects. After switching to Animation, scrubbing, returning to Sequencer and stopping previews without saving, the counter remained 78. Source SHA256 remained A77EB3E1EEA02FBB96DD587E8AA0AF1852DF8E12A5ADA24F7DC299CF9AED807F. Disconnected and restored port 40100 with Auto Connect off.
Game view required temporarily enabling the imported camera (disabled by design, LiveLinkApplier.cs:540). Restored it. Lighting appeared dimmer than Blendity. Receiver reports approximate intensity, realtime point light 3 range 15. No photometric equivalence claim. Two exceptions before connection in gallery1649.log point to VRCSdkControlPanelWorldBuilder.cs:200 and VRCSdkControlPanelBuilder.cs:848 during empty scene setup. No client build in this check.
