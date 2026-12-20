## 2026-12-20 (round 851): Inspector property search and numeric editing

**Asked:** Find individual properties, restore defaults and enter precise numbers across a selection.

**Changed (task 0851)**
- In the Inspector, open the Transform menu and choose Find Properties. Type part of a component or property name. Clear returns to the existing folds.
- Right-click a Transform or supported component field label and choose Reset to Default.
- Position accepts local lengths such as +=25cm and 1ft + 2in. Rotation accepts degrees and radians. Transform and component numbers preview while dragging and apply on release. Escape cancels numeric input. Alt slows a drag and Shift speeds it up.

**Checked:** Five focused cases cover search, reset, bounds, expressions, precision, Escape, pinning, mixed selection, Undo, Redo and animation recording. See task 0851 for execution status. No geometry operator changes.

<!-- README -->
after:   On two-core systems, heavy automatic overlap checks after large edits wait briefly for the geometry to settle (round 669).
  [Find Inspector properties](docs/tasks/0851-inspector-fields.md#using-the-inspector), reset fields and enter local lengths or angles.

<!-- docs/USABILITY.md -->
after: | Four colour signals for two tab states
| Finding one folded object field or resetting it without resetting the component was difficult. | Transform menu > Find Properties filters the object Inspector. Right-click a supported label for Reset to Default (task 0851). |
