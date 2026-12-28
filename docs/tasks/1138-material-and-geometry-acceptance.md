# 1138: Material and geometry acceptance

- **Status:** in review
- **Authorization:** owner 1.2.5 plan and Hub brief 1138 at 439a18a3
- **Requirements:** R-05 surface response, R-06 imported geometry, R-11 lightmap charts, Q-03 tests. R-10 camera filters remain outside object checks. Offline reads add no frame work or undoable edits (Q-04 through Q-06).
- **Decisions:** ADR 0183 and proposed 0215, no protocol change
- **Implementation:** verification worker
- **PR:** Hub integration

## Goal
Compare measured Unity, Godot, Unreal and Blender receiver objects against a controlled source through an edit and reload.

## Scope
- In: offline comparison, fixture, receiver measurement instructions and failure controls.
- Out: changing receivers, visual scoring, editing projects or scheduling editor sessions.

## Likely files
- tools/ll125/geometry/accept.py, test_accept.py and README.md

## Acceptance criteria
1. Compare oriented triangles, UV seams and charts, face assignments, tangent frames, packed materials, transforms, evaluated modifiers, poses, weights and LOD transitions.
2. Detect inverted normals, dropped weights, incorrect channel packing, flipped charts and changes to a sibling instance including its local override. Reject incomplete evidence.
3. Check interrupted and reopened observations. Distinguish CPU controls from measured evidence and identify failed paths.

## Tests and checks to run
Run Python unittest discovery, CLI positive and corrupt controls and changelog check. Hub runs joined editor captures, native suites and CI.

## Risks and edge cases
Normalize engine axes, units, UV conventions and corner order before comparison. Unsupported features cannot count as measured matches.

## Documentation to update
Round fragment and capture instructions.

## Outcome
CPU controls passed. Independent tester rejected 694 individual field mutations and four missing stages at 439a18a3 plus this candidate. Hub retains review records, real captures and CI status.

## Joined integration at 48a814e1
Hub approved read-only native probes in tools/ll125/geometry for isolated copies of Unity, Unreal, Godot and Blender projects. Capture actual object attributes for each stage, normalize basis and winding and feed the existing strict comparator. Keep unavailable data missing, preserve raw reads and require independent measurements for remaining gates. Test conversion and rejection locally before Hub editor slots. Synthetic data earns no receiver credit.

## Blender slot
Hub assigned an isolated headless Blender slot with receiver 1a00fc99d. Exercise the probe on applied GLB corner data, material edits and a local sibling. Reopen a scratch copy in another process. Record differences and route receiver defects to 1115. No renders or live sender credit.

## Exact export 0a5b077c5
Headless Blender and Godot receiver checks only. Preserve native readbacks.
Godot 4.7.2 ArrayMesh with explicit axis-aligned input tangent vectors reads
back nominal zero XYZ components up to 0.000045779. Bound this fixture's
zero components at 0.000046 for Godot panel normals and tangent XYZ only.
Retain rejection of absent or incorrect frames, signs, and any unrelated drift.

## Godot teardown regression
Hub grants isolated headless replay with pkg-c46273b32. Test harness only.
Keep references to active override materials until both owned nodes are freed.
Require clean logs, successful baseline and edit, unchanged complete observations
except process-local mesh IDs, mesh sharing, and exact generated/explicit frames.
