<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Mesh and material acceptance capture v1

Run from the repository root with Python 3.

```sh
python -B tools/artist126/fidelity/mesh.py capture.json
python -B tools/artist126/fidelity/mesh.py --candidate FULL_GIT_SHA capture.json
python -B tools/artist126/fidelity/mesh.py --fixture > synthetic.json
```

`--fixture` writes deterministic synthetic checker data. `fixture()` returns the
same data as a Python dictionary for mutation tests. Put generated files in a
disposable evidence directory. The checker reads the capture and the checked-in room scene. It
exits nonzero on malformed, incomplete or mismatched evidence. The Hub gate can
pass `--candidate` to require native evidence for a specific revision.

## Capture envelope

The JSON object has these fields.

| Field | Value |
| --- | --- |
| `version` | Integer `1` |
| `kind` | `native` for native evidence or `synthetic` for checker tests |
| `fixture` | `patterned-room` |
| `candidate` | Full lowercase candidate Git SHA |
| `source_hashes` | Nonempty map of fixture input texture IDs to lowercase SHA-256 values |
| `rows` | Receiver observations described below |

Use scratch copies of the patterned room from task 1157. Record all fixture
source texture hashes on disk before any transfer. Use stable fixture-relative
texture IDs so two input textures with the same filename remain distinguishable.
Re-read every source in each phase, including after reopening. An observation's
hashes must equal the envelope. Do the same for the clean-import copies.

## Matrix rows

Each row has the following fields.

| Field | Value |
| --- | --- |
| `mode` | `independent` or `simultaneous` |
| `engine`, `renderer` | One of the pairs listed below |
| `scenario` | One action or geometry case ID listed below |
| `session` | Unique sender run ID, shared exclusively by the four simultaneous receivers in that run |
| `receiver_session` | Unique original receiver run ID within the capture |
| `receiver_version`, `build` | Native editor version and lowercase SHA-256 of the tested receiver build |
| `reference_evidence`, `observed_evidence` | Separate locators for the clean-import and Live Link evidence bundles |
| `late_bake` | `null`, or an object with integer `revision` and boolean `arrived_after_undo` in the Undo case |
| `phases` | `baseline`, `edit`, `save`, `reconnect`, `restart`, each with a `reference` and `observed` snapshot |

Normalize baseline and edited reference geometry to the same world space and stable identities across the four simultaneous receivers. Run every action and geometry case on every renderer in both modes. A simultaneous
session has a common scenario and revision sequence, exactly one receiver per
engine, and all four engines connected for the edit. Repeat renderer variants
across simultaneous sessions as needed. Include a slow receiver and reconnect
one at a time. Retain native connection and operation logs with each run.

| Engine | Renderer IDs |
| --- | --- |
| `unity` | `built-in`, `urp`, `hdrp`, `vrchat-compatible`, `vrchat-absent`, `vrchat-mismatched` |
| `unreal` | `static`, `dynamic` |
| `godot` | `forward+`, `mobile`, `compatibility` |
| `blender` | `cycles`, `eevee` |

Use the VRChat IDs for the three Light Volumes package states. Measure the
supported output or documented fallback from the designated project. Record
blocked or unsupported routes in the Hub release evidence with the cause and
fallback, where applicable.

| Action | Evidence |
| --- | --- |
| `ceiling-only` | The edit changes ceiling material identity and sampled ceiling pixels. Geometry, slot addresses, wall and floor bindings and their samples stay stable. |
| `wall-drag` | Drag during a large upload. The wall changes position and keeps its face and slot assignments. Geometry on the other surfaces stays stable. |
| `late-bake-after-undo` | Submit a bake, change a material, and Undo before delivery. The stale bake arrives after Undo. Its revision is between baseline and edit, and the final displayed samples and geometry match baseline. |
| `moved-light` | The light configuration and sampled displayed pixels change. Geometry, camera, exposure and color transform stay stable. |

Geometry case IDs are `editable-blockout`, `baked-blockout`, `joined-blockout`,
`ngons`, `uv-seams`, `holes`, `split-normals`, `mirrored-scale`,
`nonuniform-scale`, `array-modifier`, `curve-modifier`, `instancing`, and
`changed-topology`. Add the geometry variant to the fixture, then use a
repeatable edit and collect the phases. The changed-topology case must change
triangle count. Retain fixture recipes and native inventories to substantiate
each variant.

## Editable room source check

For `editable-blockout`, isolate the original unbaked room at identity. Edit
a material parameter, such as the ceiling tint, while preserving bindings,
positions and UVs. Keep sample locations fixed and require at least one displayed RGBA change. Use object `"10"` and zero-based face IDs `"0"` through
`"21"` as decimal strings. The checker reads the editable mesh cache and
renderer from [room.scene](../../../examples/artist126/room/room.scene)
in this checkout. It checks the clean import and receiver separately at
every phase in both modes.

| Faces | Surface | Slot | Material ID |
| --- | --- | --- | --- |
| 0–5 | `exterior` | 3 | `"3"` |
| 6 | `floor` | 0 | `"0"` |
| 7 | `ceiling` | 2 | `"2"` |
| 8–11 | `wall` | 1 | `"1"` |
| 12–21 | `stair` | 4 | `"4"` |

The renderer maps slots to `[0, 1, 2, 3, 4, -1]`. Match each world corner
and its source UV0 within 0.00005 per component. Face 7, Office Ceiling,
also requires UV0 `(-X, +Z)` at the measured corner position within that
tolerance. Every face needs its original wound boundary. For a face with
N corners, supply N - 2 oriented triangles with distinct corners. Shared
diagonals must cancel in opposite directions. This permits different
diagonals, including on the concave stair profiles, subject to the matched
tessellation rule below. Other scenarios retain their own UV expectations,
including constant UVs where appropriate.

Earlier v1 captures may contain abbreviated geometry or arbitrary IDs.
Regenerate synthetic data with `--fixture`. For native evidence, recover
the original face and material identities from retained source records and
normalize the measured corners. Recapture missing evidence. Verify the
evaluated room after rebuilding, editing, saving, reconnecting and cold
reopening on each native receiver. The cached source and synthetic fixture
provide checker inputs only.

## Snapshot fields

Record `baseline` from the existing fixture before edits. Record `edit` after
the final state is displayed, `save` after saving the receiving project,
`reconnect` after the receiver rejoins, and `restart` after closing and
reopening. Keep the final state stable across the last four phases. Capture
the independent clean import in the same receiving renderer. Its baseline
and final snapshots define the expected readbacks for those phases.

| Field | Value |
| --- | --- |
| `revision` | Nonnegative integer final source revision. The edit advances it and the save, reconnect and restart keep it. |
| `geometry_revision` | Applied geometry revision obtained from the receiver |
| `frame_revision` | Applied content revision of the displayed frame obtained from the receiver |
| `source_hashes` | Same keys as the envelope, with measured input SHA-256 values |
| `view` | Object with `camera`, `exposure`, `color_transform`, `lighting`. Use stable settings IDs or digests and finite numeric exposure, with units consistent across snapshots. |
| `geometry` | Nonempty array of normalized world triangles |
| `pixels` | Samples from the actually displayed frame and its matched flat control |

Each triangle contains `object`, `face`, `surface`, `slot`, `material` and
`corners`. Object, face and material IDs are nonempty strings. Use stable
fixture object and face identities across native conversions. Give each
instance its own object ID and keep the same material ID across restart.
`surface` is a nonempty region ID, including at least `ceiling`, `wall`
and `floor`. `slot` is a nonnegative integer binding address. Each of the
three corners supplies `position` (world XYZ), `normal` (world XYZ split
normal), `uv0` and `uv1` (each XY in the fixture UV convention). Preserve
winding in coordinate conversion and keep each attribute on its original corner.
Triangle order and cyclic corner order may differ. The checker compares
geometry with absolute component tolerance 0.00005 and enforces face, slot
and material identity. Triangulation-changing exporters need independently
verified normalization to consistently tessellated faces before this comparison.
Keep original native triangles and normalization receipts with those captures.

Within each frame, use each coordinate only once across all surfaces. Each pixel sample contains `surface`, `xy` (nonnegative integer pixel coordinates
from the top left), `rgba` and `flat` (four unsigned byte channels each).
Choose coordinates before the run, include each surface and align display
resolution, camera, exposure, color transform and lighting in the clean
import, Live Link capture and flat control. Preserve transparency. Use the
same expected and observed locations, display values and flat control values.
Each surface needs a displayed sample distinct from its flat control.
For `editable-blockout`, sample exactly the interior ceiling, wall and floor
regions. The exterior and stairs are geometry-only regions outside that view.
Retain rendered images and inspect seams, shadows and partially transparent regions.

## Evidence limits

A passing file establishes consistency of the supplied values. Hub task 098
must independently verify native evidence, its build and source provenance,
the actual display readback, geometry normalization and phase timing against
the run logs. Synthetic rows exercise the checker. Native GUIDs, editable
ownership, package and lighting fallbacks, end-to-end performance, unsupported
routes, and joined receiver runs require separate native evidence. This gate
checks displayed RGBA8 at matched precision. Keep linear HDR and texture-loss
comparisons and their predeclared tolerances with the producer evidence.
