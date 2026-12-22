## 2026-12-22 (round 990): Keep the shared doorway open in adjoining Blockout rooms

**Fixed** The Architecture preset could ask you to split a two-room Blockout into individual walls because it treated tiny rounding differences as extra openings. The guide regression checks the doorway and surrounding collision before and after Apply.
