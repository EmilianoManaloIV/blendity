## 2026-12-21 (round 948): Preserve collider edits across refits

**Asked** Keep a hand-edited floor when widening a doorway.

**Changed** Match collider parts by persistent source faces. Keep manual and locked shapes, retain parts outside the selection and stop when an edit loses its source or spans a selection boundary.

**Verification** Added native checks for doorway width, exclusions, partial refits, orphaned changes and stable IDs through splits and merges. Joined execution is pending.
