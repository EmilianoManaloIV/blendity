## 2026-12-20 (round 852): Learn follows keyboard focus and the current tool

**Asked:** Open the relevant lesson without hunting through Learn or waiting for the job tray to clear.

**Changed (task 0852, ADR 0192)**
- Learn uses stable topic identifiers and keeps existing lesson positions. Keyboard focus takes precedence over the pointer. During a Blockout resize, a short instruction appears immediately and the lesson opens after release or cancellation.
- Unavailable controls keep their keyboard explanation even if the pointer rests on another button. Unwrap links to UV Mapping from its toolbar, More menu and Quick Favorites.

**Checked:** Task 0852 records the source audit and the keyboard, job tray and handle checks for joined verification.

<!-- README -->
after: 2. Press **F1** for the **Learn** tab
   The shortcut shown beside **Help > Learn Blendity** opens help for the focused control or current task. During a Blockout resize, release the handle or cancel to see the full lesson.

<!-- docs/USABILITY.md -->
after: Preferences keeps the field being edited visible
For help without hovering, focus the control and use the shortcut shown under **Help > Learn Blendity**. For example, tab to an unavailable **Unwrap** in Quick Favorites to read its explanation, then open Learn for **UV Mapping**. This works even when a job occupies the status bar.
