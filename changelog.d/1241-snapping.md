## 2026-12-26 (round 1241): Snap Draw Piece to architectural features

**Asked:** Separate architectural targets from editor snapping.

**Changed (task 1241, ADR 0123)**
- Blockout finds wall, floor and opening boundaries within 8 cm. It uses a 25 cm grid elsewhere. Free skips snapping. Editor uses the move grid and the enabled mesh targets in Tools > Snapping. Hold V for vertices in Editor or Ctrl to suppress optional snaps. Typed heights and required opening fit checks still apply.

**Checked:** Focused C++17 syntax check using the Hub declarations and 2,160 rotated and scaled opening edge and corner cases. Joined editor, Blockout and stress runs pending.

<!-- README -->
after: [Adjust stair returns, columns, frames and room shells](docs/guides/blockout-architecture.md) directly in the Scene.
  In Draw Piece, use Blockout for architectural edges and corners, Free for unsnapped placement or Editor for the grid and mesh targets. Hold Ctrl to temporarily skip snapping.
