# Verify joined Live Link receiver exports

From the repository root, after the Hub has collected a fresh run, use PowerShell

```powershell
py -3 -B tools/vg124/live/verify.py RUN --sources ORIGINALS --fixtures tests/fixtures/vg124 --revision (git rev-parse HEAD)
```

ORIGINALS contains the three unmodified .scene files named by manifest.json.
Use the revision that actually produced the tested editor and all four bridges.
The verifier reads JSON exports. It does not launch editors or infer reception
from sender statistics. Keep raw editor exports, project copies, ID maps, engine
versions, bridge hashes, command lines, exit codes, probe coordinates and
limitations alongside the report for independent review. The report relies on
the operator to attest provenance, live connection overlap and probe setup.
A complete report requires one sender binary and all 20 live observations.
Missing files and explicit unavailable records block exit 0, as do failed checks
and captured replay. Blender contributes metadata only.

## Collection

Use isolated projects in a Hub engine window. Connect each current plugin with
its normal AC2 capabilities object and top-level vg offer 1. Read applied state
after the editor has processed pending changes. Inspect Unity generated groups
and colliders, Unreal flushed preview or baked actors, Godot root
`blendity_volume_groups` and collision shapes, and Blender object
`blendity_vg1` properties and collider metadata. Normalize decimal IDs through
the retained fixture-to-engine map. Never copy expected values into observations.
For offline comparisons, use 1050's stream replay and mark those exports replay.

Write RUN/ENGINE.CASE.json in UTF-8. Engines are unity, unreal, godot and
blender. Cases are northlight, freight, festival, mansion and mixed.
An unavailable file can contain only
`{"mode":"unavailable","reason":"no receiver project"}`.
Otherwise include these fields in every file, replacing placeholders.

```json
{
  "engine":"unity", "case":"mansion", "mode":"live", "source":"receiver",
  "revision":"<40 lowercase hex>", "binary":"<sender SHA256 lowercase hex>",
  "bridge":"1.2.4", "session":"run7", "sha256":"<original input SHA256>"
}
```

Use mode replay for recorded traffic. Capture each list in lexicographic
string order except for chronological arrays and fixture traces.

* For northlight, freight and festival use the original scene digest.
  Record `parts` as rows like `["7","6483643467777141415",false]`
  (owner, part, trigger flag), `meshes` as static mesh owner strings and
  `groups` as the list of installed group IDs, expected empty.
  For northlight physics receivers also record `support` as 48 booleans for
  completed supported stair traversals and `rays` as 1,400 booleans for
  expected helical support hits with 1 cm half-length. Keep raw hit details
  and shorter tolerance probes separate. Any false result needs investigation.
* For mansion and mixed use the manifest digest of mansion.json. Bake intact
  solids, select rooms A, C and D for 100 and B for 101. Reconnect before
  playback and record `syncEvents` during synchronization, expected empty.
  Record unbound `actions` (empty, including Blender) and installed `groups`
  (both IDs, including disabled definitions) on mansion and inside each
  mixed state for `groups`. Keep `actions` at the file level.
  Record effective `members` as rows like `["100","10","1"]` for group,
  owner and fixture part. For analytic mansion records use the vg1 member
  ID as the fixture part (1050 sends part zero). Mixed requires real AC2
  triggers with nonzero part IDs. For mansion physics receivers include 1050's unbound
  `events`, `weights` and `actions` from the fixed-tick route in mansion.json.
  Preserve event and weight row order. Compare pre-binding weights within
  0.01. Actions must remain empty.
* For mixed, use a single shared sender session with all four peers connected.
  Record integer `start` and `end` connection ticks on the shared test clock.
  Capture `members` inside each of six ordered `states`, alongside all
  installed trigger `parts` in the same format as northlight and the common
  integer checkpoint `tick`. Pause at each checkpoint until all four inspectors
  have sampled the same state. Include only enabled memberships in the export.
  Start with the mansion triggers and add part 1 of owner 10 to group 101
  as well. Hide the preview. Disable group 100. Re-enable it and disable
  only the extra member of 101. Restore that member, unlink owner 11 from
  group 100 and remove owner 11. Restore the owner and its membership.
  The other triggers must survive every change.

## Focused checks

Run with a writable isolated scratch directory. The test builds temporary
synthetic exports and deletes them on exit. It requires the original scenes.
The optional Blender check reads an actual background replay snapshot.

```powershell
py -3 -B tools/vg124/receivers/harness.py generate --sources tests/fixtures/vg124 --out SCRATCH/traces
blender -b --factory-startup --disable-autoexec -t 1 --python-exit-code 1 -P tools/vg124/live/blender_probe.py -- bridges/blender SCRATCH/traces/mansion.stream SCRATCH/observed.json
py -3 -B tools/vg124/live/test_live.py --sources ORIGINALS --scratch SCRATCH --blender SCRATCH/observed.json
```

Use an isolated Blender profile and new output paths. The Blender script
reads attachment-free generated streams only. Call snapshot(scene.objects)
inside the connected editor for live fields. Record session provenance and
observations of sync separately. Synthetic checks and generated streams
never supply live evidence.

## Edited copies of the original scenes

Keep the unchanged baseline. In each original scene export add an `edited`
object from a second transfer after edits in a scratch copy. Record installed
`groups`, enabled `members`, empty `syncEvents` and empty unbound `actions`.
Use a recorded identity map for new groups and sensors only. Preserve original
IDs on Northlight. Physics receivers also record `events` as in mansion.
For Blender the analytic mansion must have empty `parts` and `meshes`.

* Northlight puts all 41 original triggers in 300. Cross one isolated sensor.
  Also record `doorClear` and `wallBlocked` from the two physics probes.
* Freight uses group 300 with part 1 on each of two new sensor owners
  9001 and 9002 across lane and rack. Alternate sensors for 48 crossings.
  Leave a second trigger on each owner outside the group.
* Festival puts two disjoint regions in 300 (part 1 on 9001 and 9002),
  another floor in 301 (part 1 on 9003) and an overlapping stage in 302
  (part 1 on 9004). Record `labels` Floor, Floor, Stage and `priorities`
  0, 0, 10 in group order. Set distinct continuous effects on one channel.
  Cycle through 300 alone, 301 alone and 300 plus 302 for 96 crossings.
  Alternate disjoint regions on solo 300 runs. Record `winners` as the
  effective group ID at the midpoint of each crossing on physics receivers.

For zero-based crossing i, use logical actor 400+i and start outside on tick
4i. Move inside at 4i+1, sample at 4i+2 and move outside at 4i+3. Collect
Enter and Exit edges in tick then numeric group order. Preserve raw transforms,
paths and callbacks for review. Coordinates, effect values and physical hits
need independent inspection alongside the normalized results.
