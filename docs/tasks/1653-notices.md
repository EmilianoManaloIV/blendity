# 1653: Scene notification readability

- **Status:** in review
- **Authorization:** Owner requests mouse-driven usability fixes.
- **Requirements:** R-14, U-01, U-05, U-06, U-07
- **Decisions:** ADR 0085 F1
- **Implementation:** project implementer
- **PR:** pending Hub publication

## Goal

Read the remedy in a Scene warning and click its text or Fix button with the mouse.

In installed Full, Hub > New Project > Game > GalleryMouse1653 > Window > Live Link > Preview Bridge Changes > Unity Project, select local VRCDecal1649. With viewport approximately 980 by 300 at 150 percent, the Unity already references warning overlaps the object and triangle statistics and orientation gizmo and cuts off the remedy. No owner project needed.

## Scope

- In: Scene notice placement, wrapping and mouse targets.
- Out: changes to log content, action authorization or the Live Link workflow.

## Likely files

- `src/editor/toasts.cpp` in `Editor::draw_toasts` and `Editor::toasts_update`.
- `tests/test_hci.cpp` in `run_hci_tests`, this spec and the fragment below.

## Acceptance criteria

1. At 150 percent, the compact Scene view shows the Unity remedy clear of statistics and the orientation gizmo. Clicking the last line opens Console with the full warning.
2. A wrapped Paint refusal keeps a tablet-sized Fix target. A mouse click creates the surface.
3. In a 400×800 window at 150 percent, a wrapped warning remains clickable above expanded and collapsed Adjust Last.
4. Short notices use one line. Visible notices and their hit areas fit the view and each other.

## Tests and checks to run

The Hub handles builds and shared resources. Run filter `1653`, groups `hci`, `editor` and `render` on Windows and Linux, the full HCI sweep under U-07, and the native mouse reproduction above. Full CI follows publication. Geometry stress is inapplicable to this layout fix.

## Risks and edge cases

Edit Mode adds a statistics row and Tablet Mode adds navigation buttons. A shallow view can use the space beside the gizmo. A message that exceeds the remaining height ends with an ellipsis. A pane too small for a safe target can omit a notice or its Fix button. The log keeps the full text.

## Documentation to update

`changelog.d/1653-notices.md` includes README and usability entries.

## Outcome

Implemented wrapping with `Context::wrap_lines` and reserved the overlay space drawn by `Editor::draw_scene_view` and `Editor::view_gizmo_rect`. Keep the bottom edge fixed when reserving statistics, leave room for the Blockout buttons and Adjust Last, and wrap at most 2048 bytes per notice on a UTF-8 boundary. Added mouse cases for the final line, Fix and compact stack in `tests/test_hci.cpp`. Build, unit, sweep and native evidence await the Hub.

Windows Full and Lite focused acceptance passed (175 checks each across 1653-1657, local-build/verification/audit1650). Independent review cleared findings. Linux and desktop follow-up tracked in 1650.
Linux follow-up. Require all lines at 980x640 and verify clipping at 980x480 if text exceeds the available height.
