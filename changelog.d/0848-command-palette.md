## 2026-12-20 (round 848): Browse every matching command

**Asked:** Reach matches beyond the first fourteen and explain why Unwrap is unavailable.

**Changed (task 0848, ADR 0192)**
- The palette shows the visible range and total. Use the wheel, arrows or page keys to browse. Enter runs the highlighted result.
- Unwrap stays visible with a reason and a next step when the selection cannot be edited. The UV toolbar and overflow menu use the same check.

**Checked:** Task 0848 records the new input cases and outstanding joined verification.

<!-- README -->
after: Find and apply Low, Medium or High Viewport Quality from the command palette.
  Scroll through every matching command and check what Unwrap needs before running it.
