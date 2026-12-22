## 2026-12-20 (round 854): Selection, axis controls and Undo context

**Asked:** Distinguish objects and cameras with matching names, make axis labels easier to drag and identify the history that Undo uses.

**Changed (task 0854, ADR 0191)**
- Scene and Hierarchy share the active object's number. Game lists camera numbers so duplicate names can be distinguished.
- X, Y and Z drag labels get more room. In narrow Inspectors, X can sit beside the title with Y and Z below. The numeric fields alongside them keep separate click areas.
- History names the shortcut destination. Its image controls stay available before the first scene edit and above a scrollable scene list.

**Checked:** Task 0854 records source checks and joined verification instructions.

<!-- README -->
after: **Ctrl+P** plays, and **Ctrl+K**
   Use **Window > History** to check where Undo applies. Image edits and scene changes have separate histories.

<!-- docs/USABILITY.md -->
after: Preferences keeps the field being edited visible
Match the number beside an active object in Hierarchy to the Scene toolbar when space permits. Hover a Hierarchy row to see its number and full name. Game lists cameras by number and name. In **Window > History**, the header names the history under the pointer. The image buttons act on the Editing document and the list below jumps between scene steps.
