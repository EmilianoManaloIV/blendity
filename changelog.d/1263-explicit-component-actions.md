## 2026-12-25 (round 1263): Regression coverage for explicit component actions

**Asked:** Update the existing Inspector fixtures for explicit modifier confirmation and Auto Collider setup.

**Changed (task 1263)**
- The modifier fixture checks that Copy to Selected leaves both targets untouched until Apply to Compatible is clicked.
- The physics and Auto Collider fixtures open setup explicitly and check that opening it leaves saved shapes and Undo intact. The batch fixture previews the eligible mesh, reports the locked trigger and preserves both objects on Cancel.

**Checked:** Git diff whitespace check passed. Windows Clang C++17 syntax checks passed for all four test files. Joined runtime checks are pending.
