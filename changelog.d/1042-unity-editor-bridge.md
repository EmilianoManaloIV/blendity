## 2026-12-22 (round 1042): Persist Unity Live Link Volume Groups

**Asked** Link generated trigger parts to persistent Unity groups without losing local callbacks.

**Changed** The Unity editor negotiates vg1, resolves complete updates against current Auto Colliders, creates local analytic triggers and keeps local bindings on stable group components. Persist Volume Groups activates completed definitions for scene save and offline play.

**Verification** Added native wire compatibility and Unity EditMode replay checks for chunk rejection, replacement, saved callbacks, missing components and stale sources. Joined engine verification belongs to the integration pass.
