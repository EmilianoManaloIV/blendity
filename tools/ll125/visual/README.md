# Visual evidence for round 1132

Run from the repository root with Python 3.9+ and the standard library.

    py -B tools/ll125/visual/test_visual.py -v
    py -B tools/ll125/visual/visual.py CAPTURES > report.json

Use a fresh CAPTURES directory per joined revision, state and repeat.
The JSON includes every scene/profile pair. Exit 1 means failed or blocked
evidence. Exit 0 means all pairs await human review. Neither certifies parity.
Failures take precedence over blockers. Inspect both eye records.

## Preparing one pair

Use the 1126 gallery IDs in SCENES and 1068 names in PROFILES.
Start with mansion/UnityUrp/Mono/pair.json under CAPTURES. For vr use
separate Left and Right folders. Never duplicate a mono observation.
Keep original images, native reports, fixture hashes, applied feature routes,
warnings, hardware and source commits alongside the pair for audit.

See test_visual.py setUp, frame and images for an executable JSON example.
Record observed values on both sides. Run 1068 valid_look and compare_look
on the applied metadata before export. Verify actual build and scene revisions
against the joined run independently. A matched stale pair cannot be detected
by pairwise comparison. Freeze exposure, time, seed and camera. Record jitter,
denoise, filters in order with parameters, quality and the actual eye pose.

This applies to Look v1 pairs. For a Mansion capture with different seed
semantics, use the [frozen diagnostic](frozen.md#reading-sampler-controls).
Keep its sampler record out of locked pairs.

* Set locked to true only after verifying the controls. Set calibrated to true
  only for calibrated patches. Record route as native, imported or preview
  and exceptions as an array of warning and substitution descriptions.
  Leave skipped or unavailable captures absent and retain the reason and
  fallback in the run log. Keep 1131 route and 1138 geometry evidence separate.
* reference (Blendity) and destination each contain Linear and Display v1
  metadata, landmarks mapping stable marker IDs to observed pixel coordinates,
  and materials listing verified bound source IDs. Exclude placeholders.
  Check overrides separately. Use 1125 camera and swatch controls first.
* Store reference.Linear.rgb and destination.Linear.rgb as unbounded scene-linear
  Rec709 little-endian float32 RGB with identity view. Store reference.Display.rgb
  and destination.Display.rgb as sRGB bytes with matching views. Both use
  1920 x 1080 tightly packed rows from top left. Set image to the lowercase
  SHA256 hex of each raw file. Verify Blender 1120 metadata before adapting.
  For Unity 1096, Unreal 1104 and Godot 1112 decode the native display PNG
  losslessly to RGB after verifying encoding and opacity. When only display
  evidence exists omit Linear on both sides. Display diagnostics remain
  available but the missing linear pair blocks acceptance.
* probes maps lit, shadow, sky, neutral and color to distinct integer [x,y]
  samples. Pick multiple nonblack unshadowed lit points and corresponding
  shaded patches on the same surface, unobstructed sky and representative
  swatches. Inspect the full frames in 1090 for issues outside these samples.

## Reading the diagnostics

Provisional calibrated limits are 1 pixel maximum landmark distance, 5%
median absolute relative linear luminance error and 3 median CIEDE2000
per display swatch group. For triage we also flag a 0.05 absolute shift
in shadow/lit median luminance ratio and sky median CIEDE2000 above 3.
Recheck these choices with repeated captures before qualification.
Missing bindings fail even on artistic scenes. Artistic metrics have no
automatic thresholds. Record a human decision for noise, seams, reflections,
clipping, motion, filters and aesthetic differences. Check both eyes, edits,
interruption and offline reopen separately. No engine runs occur here.

## Joined gallery automation

Use Python 3.9+ from the repository root. First verify the 1126 gallery and
choose a new scratch RAW directory for each run. Generate the schedule
without starting engines. SHA is the full lowercase joined Git revision.

    py -B tools/ll125/visual/collect.py GALLERY SHA > jobs.json
    py -B tools/ll125/visual/capture.py prepare GALLERY RAW mansion UnityUrp 0 Mono --revision SHA

Repeat prepare for each scheduled scene, profile, tick and eye. Each
RAW/scene/profile/tick/eye/sheet.json starts with the gallery hashes,
camera target and requested tick. Use a fresh scratch copy staged at the given shot.
Apply the gallery setup and edits up through the tick and evaluate the
active camera with its actual eye offset. Keep each project frozen for
capture. Record the observed 1068 fields as above, with scene revision
separate from the joined Git SHA. The clock is tick / 60 rounded to the
nearest microsecond. Supply stage (initial, changed, isolated, rejoined
or deleted), route, probes, materials, landmarks and exceptions. Never set
locked until the operator has verified the applied controls. The collector
computes image hashes. Inspect native outputs before completing the sheet.

Only during the corresponding Hub engine slot, run one shot at a time.
The following uses the same four positional shot arguments as prepare.

    py -B tools/ll125/visual/capture.py reference GALLERY RAW mansion UnityUrp 0 Mono --exe BLENDITY --staged COPY.scene
    py -B tools/ll125/visual/capture.py receiver GALLERY RAW mansion UnityUrp 0 Mono --exe UNITY --staged PROJECT
    py -B tools/ll125/visual/capture.py seal GALLERY RAW mansion UnityUrp 0 Mono

* Blendity renders the staged active camera with Rasterized for display
  receivers and Path for Blender and UnityUrp. Before launching, set reference_camera
  to the native active camera name or fill in reference.Display.camera. Verify reference.log and actual output
  settings. The Blender and URP pairs need scanline RGB EXR support (including Blendity ZIP compression).
* Unity needs VisualShot.cs.txt copied to Assets/Editor/VisualShot.cs in
  the scratch project. Set native_scene to the Assets path. Set native_camera
  for names with spaces. For camera, hardware, build and quality labels
  outside 1068's ID syntax, use lowercase SHA256 of their UTF-8 bytes.
* Godot needs visual_shot.gd at the scratch project root and native_scene
  set to a res:// path. Use a real display and an active camera. The script
  supplies context from destination.Display and exports into native/.
* For Unreal, omit --exe and --staged on receiver. Supply native_camera
  (component path), route preview and unreal with fog, bloom and vignette
  numbers. In the isolated editor with one staged CameraActor selected,
  import unreal_shot.py from this directory and call unreal_shot.shoot(folder)
  with the absolute shot folder. It submits command.txt, waits for a new
  matching PNG and copies the report and image for seal. Alternatively
  run the printed console command manually. Wait for the bridge's preview saved log. Add --unreal-png
  PATH_TO_GUID.png to seal to collect the corresponding PNG and text report.
* Blender takes a staged .blend for --staged and the full 1120 request as
  blender in sheet.json (see tools/ll125/tests/1120/blender_capture.py).
  Its active camera and frame must already match. The native/ sidecar
  supplies destination metadata. Never relabel EEVEE or Cycles sampling
  as identical to Blendity merely to enable scoring.

Seal writes observations.json with hashes for every native input. Keep
the native files and reports. Recollect a failed shot in a fresh run.
Collect and compare all ticks in one pass with a new output directory.

    py -B tools/ll125/visual/collect.py GALLERY SHA --raw RAW --out PAIRS > joined.json
    py -B tools/ll125/visual/test_joined.py -v
    py -B tools/ll125/visual/test_collect.py -v

For a concurrent j1130 observation, add --live RUN and include live in
each sheet with sender, binding, peer, stage, seq and session from the
matching observed event. The receiver profile must use the 1068 spelling.
The collector reuses live/verify.py source and receiver checks. Run its
full four-way verification separately. Independent renderer runs omit live.

A missing input or mismatched control blocks that eye, including differences
in native quality or view IDs. A failed eye takes precedence over a blocked
one. The report rolls up all ticks into 110 cells. Display-only exports
can diagnose defects but leave the pair incomplete. Mono-only bridges
cannot qualify stereo. Alpha must be opaque. No metadata check proves
camera staging, provenance, or human visual approval.

## Package preflight and j1130 inventory

Run from a Git checkout containing the package revision. Use the verified
1126 gallery, a clean exported package and a fresh scratch directory.

    py -B tools/ll125/visual/stage_jobs.py PACKAGE SHA GALLERY STAGED
    py -B tools/ll125/visual/stage_jobs.py PACKAGE SHA GALLERY STAGED --check
    py -B tools/ll125/visual/inventory.py PACKAGE SHA GALLERY DRIVER_ROOT DRIVER_SHA > inventory.json

The staging command checks the package visual, live, gallery and receiver
capture sources against Git, allowing CRLF. It records byte hashes, copies
the gallery, adds an active perspective camera to each reference copy and
prepares a sheet per profile and shot. Check before making any edits.
Keep STAGED as a pristine template. Use a separate working copy per run.
Read jobs.json for paths, setup, due edits and capability limits. Use its
gallery/ and raw/ directories for the capture commands above, skipping
prepare. Complete the listed setup and edits in working copies first.
The camera copies do not apply lighting, materials, animation or route edits.

The camera uses +Z forward and parallel stereo offsets. Defaults are a
36 mm horizontal gate, 0.1 m near and 1000 m far unless the fixture
overrides them. Physical lens and horizontal angle requests are converted
to vertical FOV at 16:9. The additional VR tick 120 copies under controls/
use 0.03 m near. Keep them separate from the scheduled 0.2 m views.
The requested_camera field records targets only. Blender request templates
use the gallery tick as frame and require the actual hardware, pose,
revision, view and sample count. Verify the frame mapping and the applied
camera before marking any observations locked.

Inventory runs the package's CPU audit on each finished driver scene.
Supply the revision actually used for that run as DRIVER_SHA, even when
auditing an older run. A missing partial.json is pending. An audit error
blocks the scene. Exit 0 only indicates ten audited partial scenes.
The report lists native controls, render flags, file candidates and
acknowledgments. It never supplies render evidence or replaces --live.

## Unity 6 URP diagnostics (1336–1338)

Use a fresh Mono job from the joined tools. Copy the updated VisualShot
script and use the matching 1337 bridge. Specify both native_scene and
native_camera. Use the staged reference camera and a full CPU Path build
with Embree and EXR support. The reference command saves PNG and half EXR
from one job. It creates a random run ID in reference.json and passes it
to the child as BLENDITY_REFERENCE_ID. Keep both BLENDITY_REFERENCE_V1 log
lines. The collector checks the two file hashes and identical job settings.

Use linear project colour, HDR, scale 1, MSAA 1, no anti-aliasing or post
processing. Keep image.png, image.png.json, image.linear.json and the
top-left RGB32F_LE image.linear.rgb together. Do not convert a PNG.
Keep locked false and leave the generated output descriptors in place.
Before sealing, fill in destination.Display with camera, hardware, build,
quality, near_m, far_m, projection, sensor_mm and lens. Use the observed
labels and raw clipping values. For this nonphysical perspective camera
use the equivalent 36 mm horizontal gate and compute lens as
10.125 / tan(verticalFov / 2) with the angle converted to radians.
The collector checks this representation against the measured FOV,
matrices and gallery. It preserves the original nonphysical camera data.

Leave playback time, applied Unity exposure and other unknown settings
absent. A bypassed volume value cannot establish exposure. A successful
decode produces four RGB files and diagnostic.json with raw and decoded
hashes. The eye stays blocked, including when the local clocks agree.
The two Unity requests cannot establish shared playback, sampling,
ordered filters or a matched display transform. No pair.json is produced.
Retain the sealed originals for the next investigation and obtain new
native observations before attempting qualification.
