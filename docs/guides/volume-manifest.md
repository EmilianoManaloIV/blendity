# Offline volume companions

Send the mesh file and its matching `.vgmanifest` together. A mesh file alone
carries no Blendity volume behavior. The companion describes groups, member
geometry or trigger references, and effective profile requests. It contains no
scripts, local handler registrations or active contacts. Keep the native scene
for editing, including overrides, locks, provenance and ungrouped members.

## Export and preview

In the Blendity console, export from the source scene and preview against the
destination scene. Quote paths containing spaces.

```text
volume_groups manifest_export "Transfer/Hall A.vgmanifest"
volume_groups manifest_preview "Transfer/Hall A.vgmanifest"
```

The console reports format validity, matched owner count and individual issues.
For trigger members, export checks installed AC2 trigger IDs and the source
revision. If the authored revision is zero, the companion uses the current
installed source. Repair missing or stale triggers before trying again.

A file adapter assigns each exported node a stable nonzero token. Preserve that
token in the destination or in an explicit object map. Record a fingerprint
of the geometry in its exported representation. At preview time, recompute the
fingerprint from the imported geometry using the same convention. Copying the
old fingerprint would conceal edits.

For native mesh owners with preserved scene IDs, the C++ editor adapter in
`src/editor/vg124/manifest.h` provides the following workflow.

```cpp
using namespace bl::vg124;
if (export_manifest(source, manifest_meshes(source), "hall.vgmanifest")) {
  auto report = preview_manifest("hall.vgmanifest", manifest_meshes(destination));
  // Inspect report.valid, report.issues, report.owners and report.groups.
}
```

For a format that reassigns IDs, supply explicit `ManifestObject` records.
For example, source owner 11 exported with token 501 and fingerprint 17
matches destination owner 22 with token 501 and fingerprint 17. Renaming
either object or calling both objects Hall has no effect. A second node
with token 501 makes the match ambiguous. Fingerprint 18 signals a change.
Repair the mapping or regenerate the pair after editing. If a format discards
IDs, do not guess from names, hierarchy order or similar geometry.

A valid report means the companion parsed. Check issues even on success.
The owner map lists accepted source-to-destination IDs. Groups still use
source IDs. Preview flags invalid local geometry on enabled analytic members.
Check destination world transforms separately, and verify trigger parts and
source revisions against local collision
data separately. A local adapter must validate each purpose, version, key and
typed field against a trusted local binding before use. Missing or disabled
effects remain inactive. Preview never installs handlers, changes the scene
or fires events.

## Version 1 records

UTF-8 text uses LF line endings. The first line is `BlendityVG 1`.
Object lines have the form `O owner token fingerprint`, with positive decimal
64-bit integers. Each `G group` line introduces a complete vg1 set with
sequence 1, one JSON chunk per line. The final line is `END`. Preserve ordered
profile references and use the effective fields in each group's effects.
Different groups may override the same profile differently.

The vg1 limits are 1 MiB per line, 256 chunks, 16 MiB per group and 65,535
members per group. Analytic geometry uses owner-local metres. Trigger
references need matching collision data delivered separately. A fingerprint
detects accidental changes and cannot establish who produced the file.

The whole companion is limited to 64 MiB, with at most 65,535 object
records and 65,535 groups. The final LF is required. Disabled, missing and unsupported
profiles retain their IDs without an effect payload. Preview cannot distinguish
those reasons from the ID alone. A malformed companion
yields no partial owner map or groups.

The native adapter uses `blockout_mesh_hash` on the mesh filter data. It
includes positions, connectivity and attributes such as UVs. A conversion
that changes vertex order or attributes can therefore require repair even
when the result looks identical. The native helper skips owners without
meshes. Supply explicit records for those owners or export will fail if a
group references them. Use a lowercase `.vgmanifest` extension and an
existing output directory. Successful export replaces the named companion.
