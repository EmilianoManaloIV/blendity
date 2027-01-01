## 2026-12-31 (round 1695): Scroll History in a short dock

**Asked:** Keep image Undo and Redo and every scene step reachable by mouse.

**Fixed (task 1695, ADR 0085 F6)**

- History scrolls the whole panel when its headings and image buttons leave too little space for a scene row. Taller panels keep the headings fixed.

**Checked:** Eight focused runs passed on Windows Full and Lite (279 checks each) and Linux. Includes live UI sweep, History, Editing and masks.

<!-- README -->
after: Use **Window > History** to check where Undo applies.
   In a short History panel, scroll to reach the image buttons and scene steps (round 1695).

<!-- docs/USABILITY.md -->
after: | Undo after Duplicate or Delete lost the object selection.
| A short History panel could hide image buttons and scene steps. | Scroll the panel to reach both histories (round 1695). |
