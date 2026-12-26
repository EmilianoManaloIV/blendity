## 2026-12-26 (round 1240): Choose how Draw Piece places corners

**Asked:** Keep the placement mode visible and remember it per project.

**Changed (task 1240, ADR 0123)**
- Choose Free, Blockout or Editor in the Scene view with Draw Piece active. An underline marks the selected mode. New projects start in Blockout. Scripts can use `blockout roomopt placement free|blockout|editor`.

**Checked:** Focused C++17 syntax check with the project settings contract. Joined project reopen and viewport checks pending. No geometry operation changed in this round.

<!-- README -->
after: stairs, arches and columns; SketchUp-style drawing and Push/Pull.
  Draw Piece shows Free, Blockout and Editor at the bottom of the Scene view. Each project remembers its choice and starts in Blockout.
