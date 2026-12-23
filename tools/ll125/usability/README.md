# Live Link journey audit

Run in a Hub editor slot on the joined revision. Use a fresh copy of the same
Mansion fixture per case, isolated preferences, project and trash. Keep original
projects and installations closed and untouched. Save the fixture manifest (fixture.json)
(including bridge versions, peer revisions, profiles, input hashes and scratch
launch command), recordings and report together outside the checkout.

From this directory run the following with Python 3 and UTF-8 redirection.

    py -B journeys.py plan > run.json
    py -B journeys.py outcomes
    py -B journeys.py check run.json --revision FULL_JOINED_GIT_SHA
    py -B -m unittest discover

Fill in the operator, host including OS and display, revision and SHA-256 of the
manifest in lowercase hex. Each case key names theme, UI scale percent, dock
width in logical pixels and input method. Use a 600 logical pixel dock height.
Show actual scale and bounds on the recording. Use a separate recording per
case with input overlay, relative filename and file SHA-256. Keep the original
color capture and inspect it in grayscale too.

Record the initial selected authoring object IDs, original authored transform
and material values (canonical string or digest) and previous valid bake ID.
Keep these objects selected through every transition. Use a saved state with
the same selection for reopen. Track authored values separately from peer,
job and focus state. Use an object with a local material and manual collider,
a separate untouched object and an unrelated scratch project as controls.

## Walkthrough

1. Open Window > Live Link. Connect a legacy Unity 1.2.4 peer alongside
   current peers. Select Unity and verify normal legacy sync with extended
   features unavailable. No bake should start.
2. Read the missing feature reason and remedy. Check the version preview
   against a copied Unity project, with no installation. For setup the
   producer command is 'livelink install preview unity D:/scratch/Game'.
3. Switch the fixture peer to the prepared current bridge with a ready offer
   and reconnect from the workspace. Verify a fresh session and applied
   revision. A connected socket alone is insufficient.
4. Inspect Blendity, Unity, Unreal, Godot and Blender for the same camera.
   Try next, zoom, wipe and reset. Introduce a frame mismatch and confirm
   scores disappear with an explanation. Restore matching frames. Missing
   capture providers block this step.
5. With a stale but displayable bake, inspect scope and estimate. Explicitly
   start the supported rebake. Observe progress while navigating the dock.
6. Cancel mid-job. Verify the last valid picture throughout and no partial
   commit. Record the displayed bake ID at start and cancellation.
7. Have another peer propose a conflicting wall transform. Reject and
   verify the local value survives.
8. Review a fresh proposal for wall transform, floor material and lamp
   transform. Accept only both transforms. Verify both changed together.
9. Undo once. Check both original transforms and the untouched material.
10. Redo once and compare the entire accepted state.
11. Undo once again, then save and close. Disconnect the sender.
12. Reopen the isolated saved copy offline and verify original values,
    selection, native data and absence of replay writes.

For keyboard cases traverse forward and backward, activate with keys and
escape back to the previous context. For pointer cases click, scroll and
dismiss with the pointer. Never substitute a console shortcut for unreachable
controls. Log the actual sequence prefixed by 'keyboard ' or 'pointer ',
increasing recording offsets in milliseconds, literal visible status text,
selection, authored state and picture ID for each step. Use the matching
outcomes string only after observing it. Record failures in place.

At every step verify whole decisions and labels after permitted scrolling,
visible focus that can leave the panel, readable grayscale and explicit
non-color status. Compare controls against baseline and inspect the sender
log for echo writes. Set each audit field to true only on success. Leave
blocked observations null. The command exits 1 for incomplete evidence.
It checks consistency and hashes. An independent reviewer must inspect
recordings, controls, manifest and logs before granting UI acceptance.
Responsiveness timing and image parity have separate Hub gates.

## Joined native navigation measurement

Use the Hub build and editor slots. From the repository root, in scratch,
build just the driver linked against the joined editor engine. Use a fresh
output directory per invocation. Substitute the joined SHA for REVISION.

    cmake -S tools/ll125/usability -B D:/blab/p125/s1137/build -DBLENDITY_NO_LIBS=ON -DCMAKE_BUILD_TYPE=Release
    cmake --build D:/blab/p125/s1137/build --config Release --target ll125_journeys
    py -B tools/ll125/usability/run.py D:/blab/p125/s1137/build/Release/ll125_journeys.exe D:/blab/p125/s1137/first --revision REVISION --case Dark-150-320-keyboard

Single-configuration builds put the driver directly in the build folder.
The same tree can build Blendity and blendity_tests. For Ninja on Windows
use a Visual Studio x64 developer shell and -G Ninja. The driver inherits
the engine runtime library and MSVC builds the large tests with /bigobj.
Omit --case for 60 serial invocations. The runner creates a new project,
preferences, cache, AI directory and trash in each case. Use the runner
to launch the driver. Each case starts a headless editor and a detached
Live Link dock. Width and height are the full window including the tab
strip. Navigation uses actual input events. Check events.tsv for frame,
action, key, modifiers, pointer coordinates, wheel delta, focus bounds
and undo count. Target rows identify the frame before activation.
Inspect paired PNGs for focus rings, legible decisions and non-color cues.
Failures retain driver.log and a failure frame when available.

The driver requires joined j1083 and j1071. It selects Godot and Unity,
enables identity on the scratch scene, restarts the listener with a connected
legacy client, checks replacement by a current loopback hello,
exports diagnostics, declines the bake confirmation, opens
comparison, exercises zoom and reset, and exports all five missing-view
statuses through a private clipboard callback. Zoom and reset input is
recorded. Their visual effects require loaded images and manual review. Keyboard runs also test
Escape and F6 recovery. Fixture undo, redo, save and offline reopen use
editor commands and a second editor instance. The runner checks the trace,
image headers and comparison export and records hashes in measurements.json.
The supplied revision is an operator assertion. Verify it against the build.

This is a navigation and recovery measurement only. No destination engines,
loaded captures, actual rebake, proposal conflicts or timing are certified.
Keep measurements.json separate from the guided run.json above.
