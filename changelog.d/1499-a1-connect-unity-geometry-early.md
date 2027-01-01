## 2026-12-28 (round 1499): Shared Unity wall meshes

**Asked:** Keep one managed Unity mesh for linked placements and preserve each placement's components.

**Changed (task 1499)**
- Paired static placements can follow the source mesh at each LOD. A follower borrows its reference without claiming the source GUID. Freezing or unlinking detaches the borrowed levels before the next source edit.
- Keep the existing ownership, asset fingerprint and unrelated-reference checks. Reject an unknown source, stale handoff or mismatched geometry. When a source freezes, its verified successor keeps the same asset and the frozen wall retains its prior geometry.
- A surviving placement can start a new managed asset when the previous source is removed or its mesh splits. Other placements retain their mesh until their own verified update.

**Checked:** Roslyn syntax and offline replay inventory checks. The removal and rebind regression awaits a native Unity run.

<!-- README -->
after: Godot Live Link can replace static compound collision
  Paired Unity Live Link can share one managed mesh across explicitly linked static placements at each level of detail (round 1499).
