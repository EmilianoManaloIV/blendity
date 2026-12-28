## 2026-12-22 (round 1113): Godot return edit staging

**Asked:** Protect local Godot work while proposing edits to Blendity.

**Changed (task 1113, ADR 0217)**
- Added opt-in single-field staging with editor Undo and live identity checks. A changed material revision, rebuilt instance or disconnected scene invalidates its pending proposal. Transform proposals require a confirmed parent.

**Checked:** Static contract checks only. Engine, editor history, session integration and joined acceptance pending.
