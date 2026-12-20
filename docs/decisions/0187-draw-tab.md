# 0187: Draw owns the interactive pen

- **Status:** accepted
- **Date:** 2026-12-19
- **Requirements:** R-07, R-15

## Context
Opening the pad started the same global pen used by Scene and Game. Mesh > Draw also exposed a second set of sketch menus. See Editor::draw_draw_window, sketch_in_world and draw_sketch_pen_menu.

## Decision
Use the existing dockable Draw window as the interactive entry point. Scope its automatic input to the pad. Keep the shared scene sketch, separate Paper history and the explicit console overlay for existing scripts. Keep 3D construction shapes under Mesh. Reuse temporary stroke buffers only within the serial editor renderer, recomputing coordinates each draw.

## Consequences
Switching back to Scene restores ordinary modeling input. Existing window IDs and layouts remain valid. Explicit console overlay users can still draw directly on Scene or Game. Reusing scratch space retains capacity but avoids a document or camera invalidation protocol.
