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
