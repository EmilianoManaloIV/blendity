## 2026-12-26 (round 1298): The public room keeps its authored material names

**Asked**
Keep the authored material names when the public room opens in Blendity or passes through the receiver probes.

**Fixed (task 1298)**
The room generator uses each authored name as its material filename. The scene, Blockout overrides and manifest reference those files with the same spelling and case.

**Checked**
Eight Windows Python tests and public fixture verification passed. The tests check the exact path inventory and fresh generation under a path containing spaces. Joined native and receiver checks are pending.
