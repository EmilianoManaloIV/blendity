## 2026-12-22 (round 1103): Unreal staged lighting and atlas inspection

**Asked** Qualify staged static rooms and inspect imported lighting separately.

**Added** Check a saved room and request a native preview build or cancellation. Inspect a revision-matched RGB atlas as a tone-mapped BMP under Saved. No imported GI assignment or project settings change.

**Checked** CPU eligibility, 1065 sample, orientation, stale and invalid data, cancellation and reopen. Independent float tests repeated under fast math. Unreal build, native bake, cancel, cook and platform stress remain Hub checks.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets
  Unreal can check staged rooms for CPU Lightmass and preview imported RGB atlases separately (round 1103).
