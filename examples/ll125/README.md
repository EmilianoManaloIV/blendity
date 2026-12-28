# Live Link gallery

Run from the repository root with Python 3. Use a fresh output directory with an existing parent.

```powershell
$src = 'C:/Users/trick/Downloads/Blendity - Collider Tuning'
py -3 -B tools/ll125/gallery/gallery.py prepare $src gallery-copy
py -3 -B tools/ll125/gallery/gallery.py verify $src gallery-copy
py -3 -B tools/ll125/gallery/check.py $src
```

Supply your own directory of unchanged Northlight Exchange, Cross-Dock Freight and Festival Square
.scene files matching tests/fixtures/vg124/manifest.json. Preparation checks the inventory and hashes
before creating output. Verification reopens and byte-compares all 20 expected files against a fresh
generation. Other files are ignored. After interruption or a failed check, retain the partial copy for
diagnosis and prepare another directory. Never point the editor at originals.

## Replay

Open each .scene in an isolated project copied from the verified directory. Use the same-stem JSON
as a run sheet. Save the unedited baseline, then stage setup on copies. Logical IDs need a retained
native ID map per receiver. New scenes contain mesh solids and analytic groups. Lights, material
settings, rig, probes, stereo camera, streaming and local actions described in setup require staging.
Keep receiver overrides intact. Run unbound first, then bind locally for effect checks. Never synthesize
an observed callback from a route. Blender contributes metadata and preview only.

Use Y up, metres and absolute 60 Hz ticks. Sample route positions discretely in order with edits applied
before sampling that tick. Hold the last pose between checkpoints unless the run sheet specifies motion.
Use a fresh actor per crossing where actor IDs change. Capture from xyz toward target, overriding camera
defaults per pose (lens uses horizontal sensor fit). Apply failures in separate runs. Retain observed
traces, before and after frames, raw transforms, versions, hashes and local changes across reconnect,
save and cold reopen with sender closed. Record unsupported capabilities explicitly.

- Northlight, Freight and Festival use the original inventory and then staged groups from
  [the prior live checks](../../tools/vg124/live/README.md). Set memberships and priorities from
  the run sheet. Compare events before post-route edits. Restart the route clock on replay.
  For Northlight, run each support path independently in listed order, one point per tick.
  Cast down from 1 cm above each ray center to 1 cm below. Coordinates are reconstructed from
  the pinned stair geometry at the prior sample counts. Record continuous controller walks in
  both directions separately. Filter solid probes separately from triggers.
- Mansion and Mixed start from the same intact Mansion scene. Use fixtureSha256 for the prior
  mansion.json verifier and sha256 for scene bytes. Stage Mixed AC2 parts before initial sync.
  Pause the edit clock at each of six checkpoints and replay the short actor path on a separate
  local clock. Observe both group definitions even when disabled. Preserve independent solids.
- Outdoor, Night, Underwater, Character and VR supply static occupancy edges in expected.vg_edges
  in exit-before-entry order. Check staged effects separately. Distinguish simulated eyes from
  headset captures and streamed vertices from editable animation.

A matching CPU digest establishes reproducible fixture bytes only. Native parsing, edited project
reopen, receiver observations and renderer comparisons require the joined Hub runs.
