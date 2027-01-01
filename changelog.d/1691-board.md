## 2026-12-31 (round 1691): Keep saved papers as references

**Asked:** Retire 2D Drawing and keep existing artwork available.

**Changed (task 1691, ADR 0255)**

- Boards > Add Paper and Project drops link existing files. Double-click selects the item. Board export and Sequencer cards read the saved drawing.
- Removed New Paper Here, the two Board editing commands and the retired Learn instructions. The replacement lessons cover Scene views, reference images and paper cards in the same topic positions.

**Checked:** Source review covered the menu, console, thumbnail and export paths. Replaced round 325 authoring checks and the round 391 setup with serialized paper fixtures. The hub will run the Board, assets and editor groups and installed mouse replay.

<!-- docs/USABILITY.md -->
after: | Drawing on the Draw tab's Paper drew into the scene
| Double-clicking a Board paper opened the drawing editor. | A double-click selects the reference. Boards > Add Paper displays an existing drawing for viewing or export (round 1691). |

<!-- docs/ARCHITECTURE.md -->
after: | `BoardItem::Paper`, `Editor::board_paper_picture`
| `Editor::board_paper_picture` and `board_export_draw` (`editor/board_window.cpp`) | Board thumbnails and Sequencer cards share a picture from the saved paper. Export renders the source file at the requested size. The Board keeps the original reference path (ADR 0255). | - |
