# Volume Group reference data v1

Run `py -3 -B tools/vg124/fixtures.py --check` from the repository root.
Append --sources DIR for the three unmodified round 1006 .scene files.
The manifest pins their raw SHA-256 and original counts. Keep these external.
Only use --write to regenerate the synthetic data after an intentional change.

XYZ metres, Y up. Each box is a desired region identified by a fixture-wide
part string and owner string. Bounds list minima then maxima. Groups refer to
parts. Sample the point actor at every path index starting at tick zero,
without interpolation. Events list tick, actor, group, phase in tick then
numeric group order. Weights list actor, group, samples for a 1 m linear
inside fade measured from the union exterior. Stress teleports between two
occupied buildings in one step. No intermediate exit is expected.

For bake tests use solids as input cuboids and boxes as independent targets.
Use eight vertices per solid and triangulate each face outwards. Concatenate
by solidOwners (default 10), with no welding. For mansion retain room labels
and seeds in part order for the original bake. For each variant start fresh,
remove zero-based solid indices after baking, drop construction metadata
when history is false, and concatenate owners into one mesh when merge is
true. Keep original IDs in the comparison map. The portal is an optional
temporary cut separating A and B. Parts in review have exterior leaks and
must never be silently applied. The event trace describes the explicitly
selected intact rooms, including a separate B alarm, before any damage.
