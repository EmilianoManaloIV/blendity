## 2026-12-22 (round 993): Fit simple boxes to adjoining Blockout rooms

**Asked** Generate simple colliders on a set of Blockout rooms without filling their interiors.

**Changed** Basic preview resolves nested orthogonal room boundaries on current live results and unchanged bakes. Stale results cannot be applied. Apply appears above the part editor, with batch guidance for checked rows.

**Verification** Preview two rooms, check their walls, floor, lintel and shared opening, then Apply, reload and Undo on live and baked geometry. Verify stale edits and a low part budget leave the object unchanged.
