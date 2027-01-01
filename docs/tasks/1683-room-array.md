# 1683 Repeat generated opening parts with a room Array
- **Status:** in review
- **Authorization:** Owner requested mouse-driven subsystem testing and immediate fixes. Local only.
## Reproduction
Mouse1683/Arcade, installed Full B054F63F. Select the Blockout with a Single door and Grid window. Inspector > Add Modifier > Array, count 3. Wireframe shows three shells with cuts and one set of fittings.
## Acceptance
1. Offset arrays over the root use the input shell bounds and constant offset, including fit length, and compose with opening repeats. Handle upright Y radial arrays. Preserve existing safeguards for invalid and oversized placement sets.
2. Follow the normal generated-part contract (ADRs 0149 and 0150). Keep originals, pivots, slot IDs on spacing edits, local modifiers and opening materials. No second cut or ordinary child replication. Shrinking or removing the array removes managed copies only.
3. Check door, frame, glass, rotation, count changes, undo, save/reopen and Bake visibility. Exercise Inspector on the desktop. Do not change mesh data formats. Document unsupported stack combinations.
## Ownership
| Role | Files |
| --- | --- |
| Hub, cross-cutting geometry | src/editor/blockout_editor.cpp, docs/tasks/1683-room-array.md, changelog.d/1683-room-array.md |
| Test engineer after implementation | tests/test_blockout_parts.cpp |
| Reviewer after tests | Read only |
No overlap with completed 1677–1682. The editor owns generated placements. The scene kernel continues to cut each opening only in the source shell.

Desktop evidence in Mouse1683/Arcade. The installed build saved three shells with 13 objects. Candidate Full showed all three sets in wireframe, 21 objects, then 17 when Count was dragged to two and 21 again after Undo. Windows Full and Lite each passed 165 assertions in *-1683-arr83.log. Leading Arrays only, through one upright radial operation, viewport enabled state and the existing 256 placement guard.

Review extension. Hub additionally owns src/editor/panels.cpp for the root Array visibility controls. On styled room roots the Camera and Eye switches move together because the generated hierarchy is shared. Explain that in the Inspector, including older stacks with inconsistent switches. Guard against unsupported nonrigid radial transforms and keep ordinary nested children when generated fittings retire. Test engineer extends the same file.

## Final review and verification
Review approved panels.cpp 669BF790, blockout_editor.cpp 1AB0E9E3 and test_blockout_parts.cpp 19304F38. Full and Lite desktop binaries were linked alongside the test binaries. Six Windows filters each passed 1203 checks including 197 in 1683. Linux focused runs passed 1402, 1271 and 1747 including startup checks. See local-build/verification/audit1650/*-arr83.log and linux*-1683.log. On the reopened Full desktop the Camera click took the scene from 21 to 13 objects and Eye restored three complete wireframe sets. The 84 opening modifier stress cases had zero problems, zero newly coincident faces and zero unchecked. See *-arr83.stress. Older scenes with switches already out of sync need an Inspector click. Profiling the descendant scan for unusually large hierarchies is a follow-up. No engine transfer was performed with this fixture.
