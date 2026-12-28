## 2026-12-26 (round 1239): Search modeling commands by name or shortcut

**Added:** Command Palette finds Edit Mode tools with no shortcut, synonyms such as weld, and every current binding, including remapped and secondary shortcuts. Unavailable modeling commands stay in the results with the required mode or selection. Modeling Tools categories respond to keyboard focus. The Snapping section has separate Editor placement switches for vertices, edges and face centres.

**Checked:** Covered remapping, Enter and Escape, edit-tool dispatch and Undo, keyboard disclosure, and individual placement switches with headless editor fixtures. Joined runtime and matrix checks are pending.

<!-- README -->
after: **Modeling Tools** suggests actions for the current selection.
  Search the **Command Palette** by name, modeling synonym or a current shortcut. Unavailable commands explain what to select or which mode to enter.

<!-- docs/USABILITY.md -->
after: | The next modeling action was buried in the full list of tools.
| An unfamiliar modeling command was hard to find or appeared to do nothing. (round 1239) | Search for tools by name, synonym or shortcut. The palette explains what an unavailable command needs, and Modeling Tools categories can be folded by keyboard. |
