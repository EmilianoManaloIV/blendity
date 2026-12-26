<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Lighting acceptance for Blendity 1.2.6

Run from the checkout root with Python 3.9 or later. On Windows, use
`py -3` in place of `python`.

~~~sh
python -B tools/artist126/lightcheck/check.py --matrix
python -B tools/artist126/lightcheck/check.py /scratch/lightcheck/report.json
python -B -m unittest discover -s tests/artist126/lightcheck
~~~

`--matrix` prints 234 case keys. Unity covers Built-in, URP, HDRP and VRChat
with compatible, absent and mismatched Light Volumes packages. Unreal covers
static and dynamic lighting. Godot covers Forward+, Mobile and Compatibility.
Blender covers Cycles and EEVEE. Test three ownership policies and three bake
schedules, solo and with all four destinations connected.

Exit 0 requires full live coverage, passing lighting in each destination and
demonstrated fallbacks for unsupported routes. Exit 1 reports incomplete,
failed or synthetic evidence. Exit 2 reports invalid evidence. Independent
review corroborates reported observations against original logs and captures.

## Capture procedure

1. Use the Hub-approved candidate and disposable room. From the joined
   checkout run `python -B tools/artist126/room/a126_room_fixture.py prepare NEW_DIRECTORY`
   and `verify NEW_DIRECTORY` on the pristine fixture. Retain `room.json` and
   edit a copy. For companion data checks run
   `python -B tools/artist126/quality/a126_quality_reference.py generate NEW_DIRECTORY`.
2. Add the owner-17 lighting fixture to mesh revision 7 with UV1. Place the
   reflection probe at `[0,1,0]` metres with world bounds `[-2,0,-2,2,3,2]`.
   Move it to `[2,1,0]` and translate the bounds by `[2,0,0]`. Use differently
   lit areas so sampled irradiance changes. Move the test light and record
   the displayed response. Read the position, influence bounds and
   irradiance from the destination in fixture-space XYZ and linear RGB.
   Log the individual light probe positions and any metadata-only data.
3. Start at atlas revision 3, page 0 and scale/offset `[0.5,0.5,0.25,0]`.
   Repack to revision 4, page 1 and `[0.5,0.5,0,0.25]` while keeping owner,
   mesh revision and UV set. Sample the applied sentinel texel before tone
   mapping. For transfer, use source RGB `[8,2,0.5]`, direction `[0,1,0]`
   and shadowmask `[0.125,0.375,0.625,0.875]`. For a local rebuild, verify
   the same normalized binding and recover all three planes, with at least
   one channel above linear 1.
4. Log negotiated support, receiver operations and the displayed per-object
   status before servicing any requested bake. Complete a supported local
   rebuild and inspect the result where applicable. Select a different
   ownership policy for the object, observe its behavior, then clear it.
   Separately protect the receiver's local bake with a local override.
   Exercise the schedule using cheap and expensive edits during a drag,
   the end of the drag and the schedule-specific action listed below.
5. Keep a known-good protected bake. Save separate byte-for-byte bake
   snapshots before the negative cases and after a partial transfer, a
   stale atlas replay, a UV or owner mismatch, Undo, reconnect, reopening
   and a write attempt while the local override is active. Log each
   rejection and inspect the still-usable displayed or native result.
   Verify project policy and schedule again after reopening.
6. For joined cases, log four simultaneously ready receivers, throttle one
   receiver, then reconnect each individually. Repeat joined sessions as
   needed to include every renderer. Separate the observations for each
   case, including when the same joined session provides multiple rows.
7. Export the actual displayed image as binary PPM: `P6`, maximum 255,
   LF header delimiters and exactly `width × height × 3` RGB bytes. A
   lossless format conversion may preserve display RGB bytes. Fix the
   camera, exposure and color transform. Capture the room, moved-light
   state, flat control with lighting application disabled, and both lit
   states from a clean import. Keep UI chrome outside the frame and
   frame the surfaces affected by the edit.
8. Have an independent reviewer inspect the trace, status, native data,
   protection checkpoints, captures, visual seams and shadows. Include
   their conclusion and trace locations in the report.

## Report format v1

Objects have exactly the listed fields. File references use the form
`{"path":"frames/room.ppm","sha256":"…"}`. Supply 64 lowercase hexadecimal
digits for SHA-256 fields and canonical `/`-separated paths beneath the report
directory. Files must be nonempty and their contents must match their hashes.

| Report field | Value |
| --- | --- |
| `version` | `1` |
| `kind` | `live` for actual capture evidence or `synthetic` for checker test inputs |
| `revision` | Tested candidate's full lowercase Git SHA |
| `build_sha256` | Tested Blendity application hash |
| `hardware` | Host, CPU, GPU and OS |
| `fixture` | File reference to the pristine fixture manifest |
| `operator` | Capture operator ID |
| `cases` | Array of case objects |

Every case contains these fields.

| Case field | Value |
| --- | --- |
| `route`, `policy`, `schedule`, `mode` | Keys from `--matrix` |
| `outcome` | `passed`, `unsupported`, `failed` or `blocked` |
| `receiver_version`, `receiver_build_sha256`, `packages` | Receiver version, receiver build hash and relevant package versions or absence. Record the installed version for mismatched VRChat. |
| `capture_id` | Unique case capture identifier |
| `peers`, `slow_peer` | Array of observed route keys. Solo uses only the case route and `null` for `slow_peer`. Joined uses one route per destination and the throttled receiver's route key. |
| `log` | Distinct UTF-8 log file reference. Begin with `capture_id=<capture_id>`, then include a nonblank trace. |
| `review` | `{"by":"reviewer ID","result":"approved","notes":"trace locations and conclusions"}`. Use `rejected` for an adverse review. |

Add `reason` for `failed` and `blocked` cases, naming the failed check or
blocking resource and trace location. Log the attempt for a blocked route and
record the version and hash of the allocated build.

For `passed` and `unsupported`, add the following.

| Field | Value |
| --- | --- |
| `capabilities` | Booleans `native`, `compatible_data`, `can_rebuild`, `package_missing`. Use `package_missing: true` for absent or mismatched VRChat. |
| `status` | Observed label `Applied`, `Needs Local Bake`, `Metadata Only` or `Missing Package`. |
| `action` | `transfer`, `rebuild`, `source-bake` or `none`. Record an actual transfer or rebuild where expected. `source-bake` records a request for compatible Blendity data in Blendity policy. |
| `native_created` | Boolean recording native lighting creation. |
| `override` | Booleans `effective` and `writes` recording whether the local override took effect and whether the receiver wrote protected data. |
| `policy_override` | `selected`, `effective` and `reset` policies, plus observed `status` and `action` for the override. `selected` must differ from the project setting and `reset` must equal it. |
| `reopened_settings` | `policy` and `schedule` after reopening. |
| `schedule_trace` | Ordered `[event,result]` pairs from the table below. Log source scheduling even when the receiver cannot consume its output. |
| `protected_bake` | File references keyed by `before`, `partial_import`, `stale_import`, `mismatched_import`, `undo`, `reconnect`, `reopen` and `override`. Use snapshots of the same bake with matching hashes and paths unique across the report. |

| Schedule | Ordered event/result pairs |
| --- | --- |
| `smart-automatic` | `cheap-edit` / `updated`, `expensive-edit` / `queued`, `editing-stopped` / `rebuilt`, `full-scene` / `prompted`, `cancel` / `retained` |
| `fully-automatic` | `cheap-edit` / `updated`, `expensive-edit` / `rebuilt`, `editing-stopped` / `current`, `full-scene` / `rebuilt` |
| `manual` | `cheap-edit` / `outdated`, `expensive-edit` / `outdated`, `editing-stopped` / `outdated`, `bake-changes` / `rebuilt` |

A `passed` case includes three more fields.

- `probe` contains `position_before`, `position_moved`, `bounds_before`,
  `bounds_moved`, `irradiance_before` and `irradiance_moved`. Use XYZ or
  RGB triples and bounds as `[minX,minY,minZ,maxX,maxY,maxZ]`.
- `atlas` contains `before` and `repacked` objects with integers `owner`,
  `mesh_revision`, `uv_set`, `atlas_revision` and `page`, and numeric
  arrays `st`, `linear_rgb`, `direction` and `shadowmask`.
- `frames` contains `room`, `moved`, `flat`, `clean_room` and `clean_moved`.
  Each contains its own `file` reference, `camera` identifier, numeric
  `exposure`, `color_transform` identifier and `lighting` identifier.
  View settings and dimensions match across all five frames. `room`,
  `flat` and `clean_room` share the initial lighting identifier. `moved`
  and `clean_moved` share a different identifier. The RGB8 mean absolute
  difference must be at least 2 between each lit capture and the shared
  flat control and between the initial and moved captures. Each lit
  capture must be within 2 of its clean import.

An `unsupported` case adds `fallback` with `kind` (`local-bake`,
`native-editable` or `prior-bake`), `notes` and a distinct UTF-8 `log` file
reference. Begin the log with `capture_id=<capture_id>` and `fallback=<kind>`
on separate lines, followed by a nonblank trace of the demonstrated fallback.
`local-bake` requires `can_rebuild` and `native-editable` requires `native`.
An absent or mismatched package requires a demonstrated `prior-bake` fallback.
Use `blocked` when compatible source output exists and obtaining it is pending.
