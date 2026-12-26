# 1329: Match Unity UV defaults across Live Link meshes

- **Status:** in review
- **Authorization:** Hub assignment under the owner-approved Blendity 1.2.5 release plan
- **Requirements:** R-05, R-06, R-11
- **Decisions:** ADR 0183 and 0213, existing wire format
- **Implementation:** uv1329 Unity receiver worker on 786c8b7e
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Let Unity accept assets for meshes without authored texture coordinates when a lightmap delivery supplies the same geometry with a synthetic UV channel.

## Scope
Correct the per-primitive UV0 default in the Unity GLB reader. Leave the sender, exact LiveLinkBulk.MatchingMesh checks and atlas rollback untouched.

## Likely files
| Owner | Files |
| --- | --- |
| uv1329 | bridges/unity/com.blendity.livelink/Editor/GlbReader.cs, this spec and matching fragment |
| Independent test engineer | tests/unity_uv1329/ standalone CPU checks |

Round 1330 owns rollback separately. No shared edits.

## Acceptance criteria
1. ReadMesh returns one Unity (0,0) pair per vertex missing TEXCOORD_0, matching explicit glTF (0,1) with a lightmap chart.
2. Authored UV0 including glTF (0,0) retains its normal V conversion, even across mixed primitives. Preserve UV2, material slots and triangle ordering.
3. Reject malformed supplied UVs as before. Keep exact mesh comparison unchanged.

## Tests and checks to run
Run focused CPU tests against baseline and candidate, inspect read-only q786 r5/r8 pairs, check fragments and whitespace. Hub owns live Unity, joined checks and CI. No native geometry operations or stress changes.

## Risks and edge cases
A missing channel differs from authored zero. Applying V conversion to a Unity default causes the mismatch reported in bake786 at 22:42. Existing imported meshes may require fresh delivery.

## Documentation to update
changelog.d/1329-unity-uv-default.md with README and usability sections.

## Outcome
GlbReader.ReadPrimitive supplies zero in Unity coordinates only for absent UV0. The explicit channel still goes through Channel validation and V conversion. LiveLinkBulk.MatchingMesh is unchanged.

Offline replay used the first asset and resident GLBs per owner extracted with the private q786/live/attrs.py record logic. PowerShell Add-Type loaded MiniJson and GlbReader for 786c8b7e and the candidate side by side. In each of r5 and r8, ReadMesh V differences fell from 240 for owner 10 and 216 for owner 11 to zero. Positions, normals, slots and triangles matched across deliveries. Resident UV2 matched baseline exactly. This checks decoded data only. Hub must repeat live dual delivery with round 1330, local edits, restore, detach and restart.

The independent test engineer ran pwsh -NoProfile -File tests/unity_uv1329/check.ps1. The candidate passed 9/9. Loading the original reader with git show and Add-Type passed 7/9, failing missing UV0 on both plain and mixed charted meshes. The explicit5 capture control had zero V differences before and after the fix.
