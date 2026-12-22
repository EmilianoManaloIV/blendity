# Building replay for 0967

Run on the joined checkout in a scratch project and trash. Keep separate reports
for each OS, build configuration and engine version. From the checkout root run

    py -3 -B tools/ac123/fixtures.py --generate OUT
    py -3 -B tests/ac123/routes/test_replay.py
    py -3 -B tools/ac123/replay.py --fixtures OUT --revision FULL_SHA --observations TRACE.json

OUT is a new scratch folder. Omit the observations argument for an inventory of
unverified runtimes. Exit 0 requires complete agreement, 1 means disagreement
or invalid input, 2 means incomplete evidence. The harness checks 0933 bytes
against the joined generator. It consumes captures, it does not launch engines.
Run the native ac123_qa group separately. It uses analytic obstacles and foot
stations to exercise save, physics planning and sweep. It cannot verify a fit,
support contact, or a player controller.

## Capture protocol

Use the manifest profile and the building, building-p10 and building-wide
assemblies in expectations.json. Apply the mesh scale before converting mm
to metres. Use Architecture, one owner per component, separate walking floor,
static defaults and no material overrides. Add a separate trigger box centred
at (0,1000,4000) mm with full lengths (1000,2000,100). Lock the indicated
manual arch pier. Add an unrelated hand-authored child and retain both.

Collect actual state in each runtime after application. Read Blender metadata
back from the scene. A sender log, decoded stream or predicted path cannot
supply a receiver or Play result. Leave a runtime out if unavailable. Preserve
raw logs and state dumps alongside the report, including reasons for gaps,
device, build, engine version and any unsupported features. The Hub must
inspect this evidence independently. Log paths and digest provenance are
operator supplied.

TRACE.json is an object with manifest_sha256 (lowercase SHA-256 of
manifest.json) and observed rows named local, jolt, unity, godot, unreal,
blender. Each row includes revision (joined full lowercase Git SHA), version,
log (evidence path), probes and snapshots. See test_replay.py for synthetic
structure only. Never use its data as evidence.

- For probes, key by the three case names. Query the received solids in order
  at all voids, all solids, then (380,1000,0) mm. Concatenate one character
  per point, 1 inside or 0 outside. Exclude triggers. Inspect Blender shapes
  from metadata. Record unresolved queries as missing evidence.
- For snapshots, start with building-p10 (initial), widen to 900 mm (edited),
  save and reload (reopened), apply an evaluated 100 mm increase to the door
  wall height and refit (modified), remove the generated door collision
  (removed), disconnect and resync (reconnected). Capture manual_before and
  manual_after for the locked pier and hand-authored child alone. Record
  non_door_before and non_door_after for all other owners immediately before
  and after removal. In a separate door_present object record a Boolean for
  each of the six phases indicating whether the generated door owner still
  has any collision. For local
  also capture export from the reimported edited file before modification.
- Each snapshot value is lowercase SHA-256 of the same normalized geometry
  inventory. Use logical owner and part IDs, type, world centre, orientation,
  full lengths, hull vertices and outward triangles, trigger and resolved
  properties. Convert to Y-up Blendity space once, round distances to integer
  mm and rotation matrix entries to millionths. Sort by owner and ID. Use
  compact sorted-key UTF-8 JSON without trailing newline. Retain the normalized
  inventories with logs. If an export loses identity or a runtime cannot
  expose a field, document the gap and omit that measurement.
- Local routes maps each case to the list of observed sweep states in path
  order. Expand steps and follow ramp contact. Local doors lists the measured
  centre classes at 639, 640, 641 mm without padding then 659, 660, 661 mm
  with 10 mm padding. Compare classes exactly.
- Local instances maps cold, cached, cancelled, edited, undo and reopened
  to arrays of 100 inventory digests ordered by manifest ID. Cancel a batch
  and drain workers before capturing. Widen only ID 37, Undo once, redo,
  save and reload.
- For Jolt and each game engine, player maps the three case names to the
  actual full-route outcome and table to the obstructed branch outcome
  (reached or blocked). Move the 300 mm radius player without adding the
  design reserve. Even the padded 630 mm gap physically admits this player.
  Track penetration and support loss in logs and count a forced crossing as
  blocked. Record triggers as the ordered callback names enter and exit on
  one wide route. Blender has no player requirement.

Transfer each result to 0970 with logs. Map unverified to skipped with a
reason. Repeat after changes to any producer, build or fixture.
