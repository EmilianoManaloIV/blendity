## 2026-12-26 (round 1302): Draw Piece placement feedback

**Asked:** Resolve the Windows failures when choosing and reopening Draw Piece placement modes.

**Fixed (task 1302, ADR 0223)**
- The underline and idle label follow the saved choice on mouse release. A rejected save keeps the previous mode. Round 1299 supplies the shared Windows settings fix required for valid choices to save.

**Checked:** An optimized MSVC probe reproduced rejection of all three keys on win4 source. With the round 1299 store, all three saved and reopened and stale writes failed. Joined viewport and drag checks remain with Hub. No geometry algorithm changed.

<!-- README -->
after: stairs, arches and columns; SketchUp-style drawing and Push/Pull.
  The Draw Piece underline shows the saved placement mode as soon as you release the button.
