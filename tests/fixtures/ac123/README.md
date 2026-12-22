# Auto Colliders reference scenes

These synthetic inputs pair source meshes with independently authored design answers.
[Task 0933](../../../docs/tasks/0933-fixtures.md#dimensioned-case-register) defines the
continuous material and cavity regions. The JSON witnesses sample those regions.
Testing just the witnesses cannot establish full route clearance.

From the checkout, choose a new or empty scratch directory outside the repository.
On Linux substitute python3 for py -3.

```powershell
py -3 -B tools/ac123/fixtures.py --generate "$env:TEMP/ac123-example"
py -3 -B tools/ac123/fixtures.py --check "$env:TEMP/ac123-example"
py -3 -B tools/ac123/fixtures.py --self-test
py -3 -B tests/fixtures/ac123/test_fixtures.py
```

Pin the Git revision and the printed manifest SHA-256 together. The checker compares
the complete inventory byte for byte against regeneration, including hashes. Keep
observations in another directory. The self-test also fills the window, removes the
near right leg, boxes the prop, removes the tunnel beam and inserts an 800 mm sill in the open tunnel. It checks the beam
between the endpoints. Each sweep checks the quadrilateral traced by the capsule axis against obstacle triangles in both directions. The sill crosses that surface and gives -320 mm including reserve. This is a design check against the reference obstacle meshes. For floors, treads, ramps and landings the checker compares upward triangles with each expected plane and extent, sums projected area and checks interior edges for gaps. Step and grade policy are evaluated separately. Route diagnostics include case scale. No fitting, timings or runtime playback take place here.

## Read ac123-fixtures/v1

1. Read manifest.json for the default capsule profile, content hashes, instance table
   and edit. Read expectations.json by case ID. Use the parts array index as the
   local feature key within that instance. A separate floor mesh is support only.
2. Look up each part in meshes.json. Use zero-based triangles with outward winding
   in right-handed XYZ, Y up. Multiply vertices by mesh.scale (numerator divided by
   denominator, default 1). This represents half-millimetres on odd-width doors.
   Add part.offset. The prop rotation and reflection are already baked.
3. The optional case.scale multiplies the entire local example, including floor,
   offsets, probes, profile lengths and paths. Translate by the instance offset
   and convert mm to metres once. Keep angles unchanged. Use the same procedure
   for the invalid sheet and degenerate triangle but infer no interior. The nested
   cavity is geometry only. Report unsupported input separately.
4. Run canonical array order and then visit indices in each order array. The
   triangle seed 1230933 resets per mesh. Instance seed 1230934 permutes visits
   without changing IDs. Evaluate the same answers in both orders.
5. Replay building-100 with the manifest prototype for each instance, then replace
   only ID 37 at (112000,0,60000) with building-wide. Its door widens from 650 to
   900 at padding 10. Preserve the locked arch pier identified by lock.part and
   lock.witness. Compare every other instance unchanged. Use building for the
   zero-padding walkthrough.

## Interpret expectations

For each part use the corresponding regions entry before applying that part's
offset. Dimensions use full XYZ extents unless marked otherwise. Walls, tables
and their openings are centered in X and Z. Door apertures begin at floor level.
Tunnel and cave outer boxes start at Z=0, centered in X. Their ceilings follow
the bore or interpolated aperture. ceiling_override holds [start Z,end Z,height].
Stairs and ramps start at Z=0, centered in X, rising toward positive Z. All
heights are measured up from zero. The nested cavity is concentric.

Treat voids and solids as XYZ points in the case frame. The generator reports
negative distances inside material and positive distances in free space. Compare against the full
regions in the register as well. Inset the empty regions by 25 mm from material,
and solid regions by 5 mm (2 mm on the thin wall). Apply the case scale to these
insets. The window is a visual opening. It must stay empty even though the adult
crossing is blocked. Keep these geometry checks separate from controller policy.

Read paths in both directions. Each points entry is [x,z] at the supporting
surface. support_y gives design elevations in matching order, default zero. Merge
any path profile overrides into the manifest profile. Use the whole polyline with
continuous sweeps. The station list is a route description, not a sampled motion
trace. Expand steps at each riser with a lift before advancing and a drop after
leaving in reverse. Use tangent contact at inclines and crests. For the building,
apply the stair profile at z=6000 and the descending ramp from z=9200 to 6000.
Check support separately and exclude legal contact from blocking obstacles.

| Reference | Independent design check |
|---|---|
| Door | Subtract 640 and twice padding from width. For 639/640/641 at p=0 and 659/660/661 at p=10 the results are -1/0/+1 mm, hence blocked/caution/clear. The centered per-side reserve surplus is half this number. physical_overlap_mm is the total width deficit before reserve. A 1 mm reporting tolerance never changes the class. |
| Tunnel and arch | The 1750 ceiling cuts the 1800 capsule at z=3000. At the arch, the central 640-wide strip has over 2100 height. At x=350 the physical side reaches 650 against a 600 pier. |
| Cave | On the fastest bend, the side distance at the centerline is at least 800 / sqrt(1.81) mm up to height 1700. Even at 1820 the half-width is 740, leaving over 550 normal clearance. At z=2000 the straight path lies 100 inside rock. |
| Furniture and wall | The top starts at 740, above 620 and below 1800. The legs start at absolute x=770. Bypasses leave 500 lateral distance. The 950 sill interrupts the center crossing. |
| Elevation | Compare each rise with 200 and grade with tan(30 degrees). A rise of 240 and grade of 0.70 violate movement policy. The landing bridge spans the full 1400 gap and leaves 400 to the back edge on the turn. |
| Prop | Inverse rotation and reflection restore the notch route at x=1000. It ends 600 from either inner face. Continuing past z=400 crosses the arm. |

Apply padding once at fit time. Record actual overlap separately from reserve
failure. Unresolved contacts are unknown. Keep predicted classes separate from
runtime observations, including unavailable Jolt and engine runs.
