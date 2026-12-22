## 2026-12-21 (round 964): Unreal Live Link receives Auto Colliders

**Asked:** Preserve simple collision, channels and overlaps across owner refreshes and reconnects.

**Changed (task 0964, ADR 0203)**
- Unreal accepts static primitive and convex snapshots with uniform responses per owner. Unsupported sets retire linked collision.

**Checked:** Receiver contract inspected against the model and wire sources. Unreal replay and live physics verification remain pending.

<!-- README -->
after: MikuMikuDance characters
  Unreal Live Link accepts static Auto Collider sets with per-owner channel and trigger settings (round 964).
