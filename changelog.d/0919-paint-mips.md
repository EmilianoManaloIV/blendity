## 2026-12-21 (round 919): Live texture paint at a distance

**Asked** Make paint visible while dragging on objects whose textures are scaled down.

**Changed** Brush strokes refresh the affected rows at every texture scale. GPU views receive the updates together. A surface that finishes loading during the stroke shows the paint already applied. Two rapid brush presses no longer move the camera.

**Checked** Compared mip levels against fresh textures, read back GPU rows, and exercised the first press, continued dragging, cancellation, a delayed surface, release and Undo.
