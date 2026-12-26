## 2026-12-26 (round 1301): Isolate command refusals from cube creation

**Fixed (task 1301):** Two modeling tests counted the pending Create Cube step against the first command search. They now verify creation in its own frame and check Undo separately from geometry and command history. The selection-loss case also checks Undo.

**Checked:** Reproduced both failures in 185 win4 checks and compiled the revised test with MSVC. The joined runtime rerun is pending with Hub. Geometry stress was outside this test-only change.
