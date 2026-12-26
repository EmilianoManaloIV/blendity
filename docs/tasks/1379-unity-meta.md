# 1379: Restore Unity capture script metadata for joined packaging

- **Status:** in review (approved for dispatch by Hub)
- **Authorization:** Hub assignment for owner-approved 1.2.5 #555 on 50df53415
- **Requirements:** Q-03, Q-05
- **Decisions:** ADR 0123, 0134. Existing tools/unity_meta.py convention.
- **Implementation:** routine generated metadata repair
- **PR:** [Hub #555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Unblock joined packaging, which rejects FrozenDisplay.cs.meta before writing the release archives.

## Scope
Regenerate only the three new editor script companions. Preserve all scripts, projects, existing assets, generators and packaging rules.

## Likely files
| Owner | Exclusive files |
| --- | --- |
| 1379 | bridges/unity/com.blendity.livelink/Editor/{FrozenDisplay,MansionCapture,MansionTransaction}.cs.meta and 1379 spec and fragment |
| Independent test engineer | tests/ll125/test_meta1379.py |

No overlap with active capture work. Run test and review sequentially.

## Acceptance criteria
1. Each named script exists with its exact generated MonoImporter metadata, stable path GUID and no duplicate GUID. Check tracked references before replacement.
2. A second generator run changes nothing and check mode passes.
3. Joined packaging produces five archives. Verify both Unity formats carry the scripts and their matching metadata.

## Tests and checks to run
Run focused Python CPU regression checks, tools/unity_meta.py --check, tools/package_bridges.py --joined with scratch output and tools/test_package_bridges.py. Independent test then review. No geometry stress or native editor runs.

## Risks and edge cases
Check for serialized references to displaced GUIDs. Preserve generated spaces on empty values and allow checkout line endings. Hub repeats packaging on its integrated revision.

## Documentation to update
- changelog.d/1379-unity-meta.md

## Outcome
On 50df53415 the generator reported exactly three differences and joined validation stopped at FrozenDisplay.cs.meta. A case-insensitive git grep for all six old and new GUIDs across tracked non-private files found only the three original definitions. After regeneration only the three replacement definitions remained in production files.
A second run wrote zero files and check mode reported zero differences. Git flags nine trailing spaces required by tools/unity_meta.py IMPORTERS for empty MonoImporter values.
Two joined runs produced byte-identical sets of five archives. The Unity tarball (95 entries) and Unity asset package (191 entries) matched source bytes and paths using tools/test_package_bridges.py sources and unity_assets. All four bridge package tests passed. Hub retains integrated import and release checks.
The independent CPU test (py -3 -B tests/ll125/test_meta1379.py) passed for all three identities and rejected the original companions in replay. All 50 Unity package GUIDs were unique.
