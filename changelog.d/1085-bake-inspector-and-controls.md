## 2026-12-22 (round 1085): Inspect bake eligibility in Live Link

**Asked** Explain mixed room eligibility and protect authored lighting.

**Changed** The inspector shows UV2 readiness, route, resolution, direct lighting policy, conflicts, stale reasons and estimates. Reveal identifies a skipped object. Start and Cancel target a specific room. Replacing authored lighting requires a separate confirmation.

**Verification** The ll125_1085 group covers mixed rooms, confirmation and cancellation. Joined editor checks remain with the Hub.

<!-- README -->
after: Unity Live Link applies completed Blendity lightmaps from
  The Live Link bake inspector explains skipped objects and asks before replacing authored lighting.
