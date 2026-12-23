## 2026-12-22 (round 0992): Keep Blockout edits inside selected groups

**Asked:** Check other operations for grouped selection mistakes.

**Changed (task 0992, ADR 0129)**
- Blockout material, tiling and build settings now respect selected hierarchy folders. Selecting an unrelated object no longer changes every Blockout. Apply Scale and Bake recognize grouped Blockouts, and selecting a parent with its children reaches each root once.

**Checked:** Added grouped command, Undo, scale, Bake, duplicate and OBJ export regressions. Joined runtime checks pending.
