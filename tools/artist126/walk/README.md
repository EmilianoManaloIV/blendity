# 1.2.6 live physics and placement acceptance

Run from the joined checkout in disposable projects. The Hub supplies the
joined revision and schedules live receivers and timed work. Record the
Blendity build and each bridge build, the OS and CPU, the receiver version
and physics backend in the run log. Repeat on each candidate configuration
required by the Hub. Keep runs and evidence sets separate.

## Prepare the capture

1. Prepare and verify the shared room fixture in a new directory with
   `py -3 -B tools/artist126/room/a126_room_fixture.py prepare OUT` and
   `py -3 -B tools/artist126/room/a126_room_fixture.py verify OUT`.
   Generate and verify the 089 reference beside it with
   `py -3 -B tools/artist126/quality/a126_quality_reference.py generate REF`
   and `py -3 -B tools/artist126/quality/a126_quality_reference.py check REF/reference.json`.
   Keep both checked inputs and work on copies. Use the room's ramp and
   deletable staircase where possible, adding the isolating geometry below.
2. Export the blank JSON template with
   `py -3 -B tools/artist126/walk/check.py --plan > walk-capture.json`.
   Make a separate working copy and fill it from the source editor and
   receiver readbacks. Record the full joined Git SHA and one run ID for
   the whole set. Set both levels of provenance to `live` only after
   observing those rows in the live editor and the actual destination
   scene. Validator tests and copied or manually predicted outputs use
   `fixture` and cannot qualify as release evidence.
3. Use one receiver at a time for `solo`. Then attach all four for
   `simultaneous`. For `slow`, delay one receiver while the others advance
   and capture all four once the delayed receiver drains. Record the
   delayed destination and measured lag. For `reconnect`, disconnect and
   reconnect each receiver in turn with the other three still connected.
   For `reopen`, save, close and reopen each project and restore all four
   links. For `clean_import`, use a new empty project per receiver and
   obtain a fresh full sync with only that receiver connected. Repeat the
   same cases from their declared initial state in each stage. Record the
   connected receivers in the template order Unity, Unreal, Godot, Blender.
4. In each capture use `setup_evidence` for the connection, delay, session,
   save/reopen or clean-project logs that establish the stage. Use
   `evidence` on each row for a log path and optional sample locator,
   trace, screenshot or dump with the observations. Keep the raw evidence.
   For Blender, read received shape data from `blendity_collider` directly
   from the linked scene. For the other three receivers read native owned
   shapes after application and run the actual physics controller. Sender
   packets and decoded streams alone cannot supply receiver observations.
5. Restore the same final authored scene before recording each capture's
   inventory. Dump stable logical owner names, owned shape kinds and
   centres, orientations, dimensions or mesh geometry, trigger states and
   transforms after converting to Y-up metres. Sort by logical owner and
   shape record and remove transient session IDs and sequences. Round
   distances to millimetres and rotation components to millionths. Save
   compact sorted-key JSON in UTF-8 without a trailing newline and enter
   the SHA-256 digest of those bytes in `final_inventory_sha256`. Retain
   the inventory next to the logs. The digest is compared with the solo
   inventory for that destination. Check that a stale receiver or a
   changed local component is visible in the retained native evidence.

## Component selection

Run the sequence on a new room and a copy of the approved baseline room
opened by the joined candidate. Add an unlocked door leaf, locked Light,
incompatible Light and an unrelated native collision object on its own
owner. Record the door's three counts as `[source Collider, source
Rigidbody, receiver-owned collision shapes or Blender metadata parts]`.
Capture `before`, `after` the action, `final` after its Undo when there
was an Apply and `persisted` after save/reopen. Check other targets by
comparing actual snapshots. `applied_targets` lists the logical IDs that
changed, in order. Report the visible reason as the row's reason code
(empty, locked, incompatible, duplicate or removed).

- Request the Physics Door preset with zero selected objects, then only
  the locked light.
- Select the compatible leaf and locked light, read the review, cancel
  once, then rerun and apply only the compatible leaf. Undo once.
- Repeat with a compatible leaf and an unlocked incompatible light.
  Confirm compatible-only application and Undo once.
- On an already configured leaf, request the same preset.
- For the removed-component rows, apply the preset as preparation,
  remove one component, then regenerate the door from its parent.
  Repeat starting with the other component. These rows start after removal.
  Save and reopen. Confirm that the rest of the door and its geometry remain
  editable, and check that the unrelated object remains unchanged.

## Placement

Use metres in Blendity world coordinates, with +Y up. Use a floor at
Y=0, an X=2 wall and a perpendicular Z=2 wall, with an opening edge at
X=2, Z=0.8. Start the piece origin at (1,0,1). Drive the same drag in the
Blockout room tool and repeat in Draw Piece, preserving both traces.
Record the visible mode and world-space origins after sync independently
for each tool. Use the fields active_mode, source_m and receiver_m for Room.
Use draw_piece_active_mode, draw_piece_source_m and draw_piece_receiver_m
for Draw Piece. Reference both traces in that row's evidence. The
comparison uses 1 mm tolerance per coordinate.

Use the horizontal Y=0 drawing plane for the wall, corner and opening
cases. The targets are within the 8 cm architectural feature reach in
world space. For the floor case, use a vertical drawing plane at Z=1.11
and place the pointer 3 cm above the floor boundary on that plane.

| Action | Free pointer or placement ray | Architectural or editor target |
| --- | --- | --- |
| New default and Blockout wall | (1.97,0,1.11) | X=2 wall |
| Free | (1.87,0,1.11) | Unsnapped |
| Blockout with Ctrl held | (1.87,0,1.11) | Unsnapped, including the 25 cm architectural grid |
| Blockout corner | (1.97,0,1.97) | X=2, Z=2 corner |
| Blockout opening | (1.97,0,0.83) | X=2, Z=0.8 opening edge |
| Blockout floor | (1.20,0.03,1.11) | Y=0 floor |
| Blockout rotated/scaled | (6.445,0,-0.94) | Scale the parent X by 2 and Z by 0.5, rotate +90 degrees about Y, then translate by (5.89,0,3) |
| Editor off | (1.87,0,1.11) | Unsnapped |
| Editor grid | (1.77,0,1.02) | 0.25 m grid |
| Editor vertex | (1.77,0,1.26) | Isolated vertex at (1.75,0,1.25) |
| Editor edge | (1.77,0,1.11) | Edge from (1.75,0,0.75) to (1.75,0,1.5) |
| Editor face | (1.87,0,1.02) | Isolated face with centre (1.87,0,1) in the plane Z=1 |
| Cancel | (1.87,0,1.11) | Cancel the drag before commit |
| Reopen Free and Editor | (1.87,0,1.11) | Save each mode separately, reopen and repeat with the Editor global switch off |

Disable competing Editor targets during each Editor case. Hold V for the vertex case. Preserve the
source's viewport feedback and any cancellation before testing the next
mode. Select another project to confirm the previous mode is stored per
project, and keep both mode state readbacks.

## Collision, stairs and cost

- Sloped floor and pitched roof start from separate 2 x 0.2 x 4 m solids
  rotated +30 degrees about X. Mirror the roof in local X as in the 078
  fit fixture. Check at the centre and one metre above the corresponding
  centre. For the narrow corridor place two explicit wall boxes with a
  0.70 m clear gap. Probe the two wall centres and the gap midpoint, left
  to right. For the mesh ramp use a closed 3 m long, 1.5 m wide wedge
  rising 1.6 m. Probe the ramp interior and one metre above that point.
- In a two-room fixture place a physical wall at each side of an opening
  and a non-solid trigger across the threshold. Probe inside the left
  wall, inside the trigger and in the far room. Inspect the trigger
  separately from solid contacts. Keep the probe order. On the same
  source owner add 65 separated manual box parts (0.25 m side length
  on 0.5 m centres). Probe the centre of part 65 and in the gap between
  parts 64 and 65. Verify all 65 native parts or metadata parts. In
  gameplay receivers time native fixed ticks for that 65-part case. Also
  probe inside and above a visual mesh with no collider.
- Use 1.5 m wide stairs, 0.16 m rise and 0.30 m going. Start with a
  straight ten-rise run from one landing to another. Use two flights of
  five rises and an intermediate 1.5 m square landing for the L and U
  turns. For the spiral, use three five-rise quarter-turn flights around
  a 1.5 m inner radius, with intermediate level landings. Keep landing
  spans at least 1.5 m and standing headroom at least 2.10 m along each
  centreline. Use ordinary architecture defaults. Fit the automatic
  choice and fit independent manual solids to the same stair. Record the
  generated or authored part count, chosen representation and any
  advertised fallback. Keep samples for Ramp, Individual Steps, Hybrid
  and Mesh overrides on the straight stair with the producer's 080
  evidence, including explicit fallback where a player/prop filter is
  unsupported.
- For both fits and directions, drive the same native player capsule
  controller from one landing to the other using movement input and the
  `player` values in `fixture.py`. Keep the per-tick input, support and
  position logs. Record whether the opposite landing is reached, visited
  landing count including endpoints, simulated ticks, uncommanded snags,
  maximum support gap and minimum overhead clearance. Do not step the
  capsule with position writes or use raycasts as controller evidence.
  Blender ends after checking owned parts and that metadata parts leave
  the landings clear. The Blender rows contain no gameplay measurements.
- Measure native CPU time for physics stepping per fixed tick in
  nanoseconds, excluding rendering, setup, input pacing and idle time.
  Measure after warm-up and keep at least three raw integer samples in
  the inclusive range 1 to 2**52 ns so half-integer medians are exact.
  Use identical
  scene, filters, player settings, cadence, and observer for both fits.
  Report compound counts, raw samples, median, 95th percentile and worst step time
  separately by receiver, context, route, fit and direction. The validator
  applies geometric checks and no timing limit.
- Test Adaptive, Continuous and Manual independently. Start with an
  enabled staircase collider with live linked parts. Begin an edit and
  disable collision, then repeat from a fresh copy and remove the
  component, then repeat and delete the object. Inspect the source on the
  removal frame before any regenerate/refit and the destination at the
  first applied sync. Verify that a pending result or retried snapshot
  cannot restore the old collision. Repeat the final inventory after the
  resumed connection and any applicable reopen. Keep unrelated scene
  objects and user-authored native collision in place.

## Stair counts and movement

Within one run use the same stair geometry, transforms, fit inputs, authored
manual parts, filters and receiver representation for each route and fit.
Keep the automatic choice and any fallback fixed. The validator compares
`owned_count` across both directions and all six stages for each receiver,
route and fit, including Blender metadata across stages. Record the actual
owned parts after application. Keep changed inputs or representations in a
separate run with a new ID. Preserve a mismatch in the original run if a
receiver changes representation unexpectedly. The v1 rows identify the fit
by case ID. Inspect the raw setup and shape records to verify its identity.

Start with the capsule centre over the first landing and finish over the
opposite landing. Count a landing visit when the centre crosses onto that
level surface. Verify each flight in order, from the first to the last
riser plane on a straight run and between the two radial boundaries on a
quarter turn. For the spiral the centre stays within the stair width at
radius at least 1.5 m. Count all simulated ticks from departure through
arrival, including the ticks containing the crossings.

Use a stationary scene and cap total horizontal centre travel at 2 m/s
at 60 Hz, including any controller corrections. This allows 1/30 m per
tick. Inspect the native trace for this cap, the crossings and continuous
support. If corrections, moving surfaces or other motion violate the cap,
retain that trace and repeat under the specified conditions.

- Straight has nine 300 mm gaps between ten risers, giving 2700 mm and
  at least 81 ticks.
- L and U turns each have two flights of four gaps, giving 2400 mm and
  at least 72 ticks. A change in heading cannot cancel distance already
  travelled on a previous flight.
- Each spiral quarter turn spans at least the chord between the inner
  endpoints, 1500 mm times the square root of two. Round down to 2121 mm
  per flight. Three flights give 6363 mm and at least 191 ticks.

The validator rounds the total distance times the tick rate divided by
speed up to whole ticks. It allows zero extra distance on endpoint and
intermediate landings, and accepts longer walks and different durations
in each direction. Timing sample counts and support gaps remain separate
observations. The totals alone cannot establish the path, speed or support
history. Review the per-tick records before accepting a live result.

## Report

Run `py -3 -B tools/artist126/walk/check.py walk-capture.json --revision FULL_SHA --run RUN_ID`.
Exit 0 requires a complete passing live capture. Missing observations,
mismatches and synthetic fixtures exit nonzero. Preserve failed runs with
their logs, and record any blocked stage or unsupported feature in the
Hub's run ledger. Provide the JSON report and original capture to 098 with
raw evidence and an independent inspection receipt. The CLI checks
reported values and provenance fields, and the reviewer checks the
referenced evidence against the actual builds and scene readbacks.
