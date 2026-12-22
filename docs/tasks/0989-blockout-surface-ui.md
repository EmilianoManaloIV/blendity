# 0989: Pick and edit a Blockout face

- **Status:** in review
- **Authorization:** The owner requested per-wall and per-face material and texture scale editing with adjustable material seams and unchanged geometry.
- **Requirements:** R-01, R-09
- **Decisions:** ADR 0129, 0206, 0207

## Scope

Remember the semantic side of a face clicked in the Scene view. Give the piece Inspector a Face Material section with a surface selector, project material, texture scale in metres, seam width and reset. Room interior and exterior settings are independent. Show the whole-piece and class defaults from 0987 alongside these overrides. Use the effective scale for generated frames, leaves and glazing. Preserve the existing Blockout-wide texscale command.

## Acceptance

Assign different materials and scales to two sides of one room, test an outside face independently, reset only one face and Undo. Verify a selected side remains editable after a rebuild. Refuse invalid IDs, materials, widths and non-finite values. Test search and selection through the normal editor commands and headless controls.
