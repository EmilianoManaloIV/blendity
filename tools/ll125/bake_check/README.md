# Bake and probe evidence

Run from the repository root with Python 3. Use an unused directory for the demo.

    py -3 -B tools/ll125/bake_check/check.py --demo scratch-example
    py -3 -B tools/ll125/bake_check/check.py scratch-example
    py -3 -B -m unittest discover -s tools/ll125/bake_check -v

The demo generates the manifest schema and synthetic files for all eleven profiles.
Its choices of supported routes are arbitrary. Exit zero means consistent evidence,
including any refusals. Keep the printed status counts with the manifest. Review
each refusal and preview separately before making capability claims.

## Recording a capture

Create a fresh bundle from measurements. Set kind to capture and revision to the
joined Git SHA. Use one row per profile and route as in the demo. Include nonempty
receiver_version, hardware, project_copy, command, camera and a lowercase SHA-256
fixture_sha256 for the input archive. Set offline_restart true only after shutting
down the sender and reopening the saved copy in a fresh receiver process.

Each profile/route folder holds before, after and offline observations.
For each phase retain the following files, substituting the phase for PHASE.

- PHASE-frame.ppm is P6 with LF separators, 1920 1080, max value 255, linear RGB8.
  Disable filters, jitter and exposure adaptation. Fix camera and exposure.
- PHASE.ppm is the 2 by 2 extract at zero-based x 480 and 1440, y 270 and 810
  in raster order. The checker samples the frame independently. Allow one code
  value for rounding. Preserve separate original HDR and display captures for 1132.
- PHASE-native.bin contains the protected authored lighting and override data.
  PHASE-A.bin and PHASE-B.bin contain deterministic exports of the disposable
  target and untouched neighbour. Include binding identity with each resource.
  Only A may change on import, preview or native success. For detach compare
  retained resources and report attachment separately. Avoid timestamps.

## Controlled edits

Arrange four diagnostic patches. Start with static gray 160 (128 direct plus
32 indirect), moving gray 128 under live light, gray 32 on target A and blue
in the mirror. Record static_direct and moving_direct as baked and live counts.
Use a single direct contribution throughout. The observed object must contain
exactly the measurements for the chosen route in check.py expected().

- Color, direction and mask replace the target with the red bottom texel of
  1065's 1 by 2 page. Record raw linear RGB before clipping. Separately check
  1125's four UV2 IDs bottom row first. Use encoded +Z with divisor one for
  direction and half visibility for the first light for mask (static gray 96).
  Record preview separately from a bound import.
- Dynamic drops the indirect term. Check the 1066 axial 100 cd spot at 1 and 2 m.
- Native replaces A with red after explicit estimate, start, progress, validation
  and commit. Partial repeats the edit with A revision 14 and B revision 13,
  then repeats unchanged. Count transferred page IDs for both operations.
- Volume samples two equal gray 64 points across a boundary. Recapture switches
  the mirror to the 1125 red +X hemisphere and records six faces. Both require
  fresh revision 14 samples. Descriptors alone cannot qualify.
- Stale advances current revision to 14 with binding 13 detached and live direct
  retained. Cancel during progress and discard staging without changing either page.
- For an unsupported operation actually attempt it, retain the previous picture
  and assets, use status refused, fallback keep, the initial direct counts only
  and the exact warning from UTF-8 attempt.log (up to 1 MiB).

The checker trusts operator provenance and recorded events. It cannot establish
that a renderer ran, verify arbitrary native file semantics or certify visual
parity. Hub must inspect raw traces and compare joined engine runs, including
legacy peers, undo, cancellation latency and local override preservation.

## Joined editor probes

Run the following commands from tools/ll125/bake_check. Use only Hub-assigned
editor slots and fresh disposable projects. No probe starts a native bake.
AtlasSmoke1095 writes assets and replaces the open scene in its scratch copy.

    py -3 -B probes.py --fixtures D:/blab/p125/s1131/Probe1131
    py -3 -B probes.py --commands "Unreal/Static lighting"
    py -3 -B check.py BUNDLE --preflight "Unity/URP"
    py -3 -B check.py BUNDLE --preflight all

Generate the pairs once in a new directory. For each profile place a fresh
UTF-8 editor log at BUNDLE/PROFILE/probe.log, for example Unity/URP/probe.log.
Keep all six generated files beside each non-Unity log. The collector validates
their bytes, then reports the log SHA-256 and observations. Use that digest in
probe_sha256 for every capture row of this profile. Capture validation reruns
these checks. Synthetic demos do not read editor logs.

- **Unity 1091/1095**. Install the joined package in the disposable project.
  Copy BakeProbe1131.cs and ../tests/1095/AtlasSmoke1095.cs into Assets/Editor.
  Create an empty Probe1131.scratch in the project root. Start the project with
  -batchmode -executeMethod BakeProbe1131.Run -quit -logFile ABSOLUTE_LOG.
  Verify the active pipeline matches the profile. This exercises the private
  linked-mesh eligibility filter with Contribute GI off and on. Built-in and URP
  also exercise real legacy page transfer, native protection and scene reopen.
  HDRP reports policy refusal. Optional channels use the receiver policy.
  Stale BAB1 is untested on this legacy path. For offline API diagnostics only,
  run ./unity_api.ps1 with the versioned Unity Editor/Data directory in pwsh 7.
- **Unreal 1099/1103**. Follow ../tests/1103/README.md to stage the saved
  /Game/BlendityStage/Room map. Use these generated pairs in Saved/BlendityAtlas.
  Run probes.py --commands with the exact Unreal profile. Paste each command
  separately into the editor console and wait for its LogBlendityBake response
  before continuing. Retain the project log including Cmd lines and copy the
  reported Room BMP as preview.bmp beside probe.log. The deliberately wrong
  package tests refusal and labels the selected run. Independently record
  renderer settings and path tracing capability. The CPU Lightmass check
  cannot prove a hardware path trace. The BMP measures inspection only.
- **Godot 1107/1111**. Copy Probe1131 and godot_probe.gd into the project root.
  Save res://Room1131.tscn with one LightmapGI named LightmapGI and a visible
  static MeshInstance3D named Probe as direct children. Use an undeformed
  ArrayMesh with verified stationary, padded, nonoverlapping UV2 triangles,
  no overrides and no prior bake. After confirming editor lightmapper availability
  create res://Probe1131/lightmapper.confirmed. Without confirmation the guard
  reports a facilities refusal. Run the EditorScript with this scene open.
  Retain its printed record. It tests native-data protection on a separate GI
  node and reads HDR samples back from the preview texture.
- **Blender 1115/1119**. Use a fresh background process with the absolute path
  to this checkout's blender_probe.py and capture standard output. Pass
  --background --factory-startup --python-exit-code 1 --python SCRIPT -- CYCLES
  and repeat for BLENDER_EEVEE or BLENDER_EEVEE_NEXT as available. Require a
  successful exit. Both profiles stage an isolated Cycles copy, exercise missing
  UV refusal and inspect packed pixels. This does not establish EEVEE baking.

Preflight output describes receiver checks only. Record actual version, revision,
renderer configuration and process exit alongside the operator trace. The check
cannot authenticate logs or infer platform support from a selected profile.
Use native job traces, full frames and offline assets for lifecycle qualification.
