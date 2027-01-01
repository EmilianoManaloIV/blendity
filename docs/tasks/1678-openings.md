# 1678 Separate repeated automatic openings on box room walls
- **Status:** in review
- **Authorization:** Owner requested broader UI testing and in-scope fixes. No PR.
## Reproduction
Installed Full default Game project Mouse1677/Arcade, Modeling Tools > Blockout > Room Box > Door Style Single > Door > select Room > Window Style Grid > Window. SampleScene.scene Door 8 and Window 11 both at (-2.1,-1.5,0), Y rotation 90. This cuts overlapping openings and obscures the door.
## Acceptance
When the default wall center of an upright rectangular box room already has an opening, find the nearest usable clear position along that wall, using actual widths and wall bounds, with modest clearance. Keep first opening centered, selected room, wall orientation, sill and floor. Only move the new piece. Respect transformed rooms and authored settings. Keep explicit pointed placement and Draw Piece unchanged. If there is no space give an actionable warning instead of silently overlapping. Keep existing command and UI routes consistent, including tests/test_blockout.cpp first wall assertions. Refuse unsafe geometry cleanly. Undo once. Test the 4 m reproduction and tight walls, existing door and window suites.
## Ownership
| Role | Files |
| --- | --- |
| Implementer | src/editor/blockout_editor.cpp, tests/test_blockout.cpp, changelog.d/1678-openings.md, this task |
| Test engineer | tests/test_blockout.cpp after implementation |
| Hub | desktop and builds |
| Reviewer | Read only |
Independent of Unity code. No data changes or dependencies.

## Implementation and evidence
Editor::create_opening calls clear_opening_position for automatic box placements. It projects active openings and their Array and Mirror copies onto the wall, then chooses the closest available centre, with a 5 cm gap between openings at overlapping heights. A refusal removes the provisional piece before any selection or undo change. The frame follows the room through blockout_piece_matrix. The placement check uses the existing wall and floor rules in blockout_stand_opening. ADRs 0129, 0149 and 0150 cover the piece hierarchy, styled parts and repeated openings.
The 1678 tests in tests/test_blockout.cpp cover the mouse reproduction, one undo, refusal and transformed placement. Three existing style tests use 12 m, 20 m and 12 m spans to fit successive openings. The room sizes test expands its wall to 6 m after checking the initial window. All existing checks are preserved. The hub runs the builds and records outcomes.

Review follow-up. The clearance check uses the radius and ring thickness for revolving doors on either side of a new opening. It also includes the sliding leaf at its current pose, using the original placement matrix for mirrored copies. The regression checks both orders of construction and both slide directions.

## Desktop confirmation
Using the mouse on the Full placement candidate in Mouse1678/Arcade, the same Game template and action sequence now leaves Door 8 at (-2.1,-1.5,0) and Window 11 at (-2.1,-1.5,1.1). Both remain children of Blockout 5. The Inspector, left Shaded Wireframe elevation and saved Assets/Scenes/SampleScene.scene confirm separate openings. The template Plane crosses the middle of the room, so it was temporarily hidden to inspect the sill and then restored. This desktop check preceded extension to sliding leaves and rotating drums. The room and style tests retain their checks and use larger spans for multiple simultaneously present openings including 3 m revolving styles and overlapping rooms. Additional fixture ownership includes tests/test_blockout_leaf.cpp for the four-door Modeling Tools case.

The 1680 build passed all 53 focused placement checks per Windows flavor. Full passed 1609 door style checks and 1672 window style checks. The final large revolving fixture uses a 10 m wall. The partially overlapping room fixture uses 8 m wall spans for a revolving door with an unusually deep wall. Independent review approved the drum change. A move onto a different wall thickness remains an unverified edge case.
