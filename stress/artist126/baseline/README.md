# Blendity 1.2.5 Live Link baseline

The approved clean source commit is 727fe12adfed8370659e21271e9b94654251219c.
Verify its VERSION and Unity, Unreal, Godot and Blender trees from any
candidate worktree. This reads the pinned Git objects and leaves the checkout
untouched.

~~~powershell
py -3 -B tools/artist126/metrics/a126_baseline_pin.py source
py -3 -B -m unittest discover -s tests/artist126/baseline -p test_baseline_pin.py -v
~~~

For each physical baseline build, supply the scratch executable and the
exact distribution archive for each bridge. If a bridge is delivered loose,
retain an archive of that particular copy and record the packaging method in
the run sheet. Record the build provenance and renderer separately.

~~~powershell
py -3 -B tools/artist126/metrics/a126_baseline_pin.py inventory --executable $exe --unity $unity --unreal $unreal --godot $godot --blender $blender
~~~

Retain the JSON stdout with the run. Repeat the command with
`--expect $baselineInventory` to check the same artifact bytes before reuse.
The inventory identifies supplied artifacts by digest only. A build receipt
establishes their source revision. Keep source pin results, package inventory
and live observations as separate evidence.

## Scratch room and receiver sequence

Use only disposable project and trash directories, including in each
receiver. Build the fixture in the pinned editor and save an untouched copy.
Use an editable rectangular Blockout 6 m by 4 m and 3 m tall, with a doorway
and separate floor, walls and ceiling material slots. Place a separate
three-step stair, 1 m wide, with 30 cm treads and 18 cm risers and attach
collision. Keep a second collider on a remaining wall as a control. Give
both opposing walls the same texture asset and give the ceiling a distinct
material. Preserve a native control object in the destination. A generated
1.2.6 room may serve as a comparison after confirming it opens unchanged
in the pinned editor. Keep its 1.2.5-saved copy for the upgrade observation.

Create two small lossless ceiling textures with four different quadrants
and swap two quadrants for the second texture. Use fixed UV mapping and
an asymmetric pattern so a reversal or slot mismatch is visible. Record
source scene and texture hashes, positions and sizes, starting and ending
stair and control collider counts, camera, light, exposure and color settings
before opening the destinations. Pick a fixed camera inside the room that
shows the ceiling quadrants, a wall and the staircase.

1. Link from the untouched copy. Save each destination project. Compare the
   room owners, mesh topology, face assignments, UVs and collision with the
   source. Capture the starting frame and sample one interior patch per
   ceiling quadrant and one each on the wall and floor.
2. Replace the ceiling texture and capture the first frame with the correct
   arrangement; compare the unchanged wall and floor patch samples. Move
   a wall by 0.5 m and finish the edit. Check exact final shape, UVs and
   ceiling assignment. Record the result of undoing and redoing the wall
   edit.
3. Close one saved destination while Blendity remains open. Change the
   ceiling to its first texture while the destination is down. Reopen the
   saved destination, let a fresh Live Link session catch up and inspect the
   new correct frame. Compare wall and floor samples, native controls,
   material and resource bindings, and surviving owner IDs. Save, close and
   reopen again with the sender stopped to verify saved data independently.
4. Resume Live Link and delete just the staircase. Check that its linked
   owner, visual parts and generated colliders are absent, its visible area
   agrees with the expected room-without-stairs state, and the wall collider
   and shared assets still work. Save and reopen again. Compare the final
   native scene and rendered frame to a clean import of the same final
   source state. Recheck the untouched fixture hashes.
5. Run a control by interrupting the connection before a ceiling texture
   update completes. Inspect the last usable saved state and unchanged
   wall data. Record any partial display, duplicates or lost references,
   then reconnect and check convergence to the exact final state. Score
   discrepancies against the build that produced them.

Run these with each approved destination and renderer configuration first.
Repeat with all four connected, introducing a slow receiver and then
reconnecting each in turn. Record unsupported, blocked and failing cases by
destination and renderer. See the [1.2.5 receiver capture procedure](../../../tools/ll125/live/README.md)
for collecting native observations and identity. Only count observations
actually made with the pinned package set.

## Timing capture

Reserve a Hub timing window. Use the same scratch scenes, hardware, renderer,
camera and workload for matching baseline and candidate repetitions. Include
empty, furnished and large scene cases and edits during a concurrent texture
upload. Record cold and warm repetitions separately, with at least five
repetitions per configuration. Include receiver versions, hardware, settings,
workload sizes, cache condition, bytes transferred, peak memory and missed
frames where observable. Preserve per-destination raw values and report
median, nearest-rank p95 and worst. Keep transfer, apply and visible
observations separate.

Measure from the actual input event to the first displayed frame verified
against the expected native revision and visible state. For complex drags
also record release to first correct exact frame. For the pinned package
without compatible event stamps, capture input and display on a common
monotonic timebase with a documented capture resolution. A successful
message or a completed apply alone supplies no visible timestamp. Mark
missing render or timing observations as unavailable. Candidate-only
previews or profiles absent from the baseline get an unsupported row.
Report a recorded package inventory and verified source pins even when
live evidence is blocked.
