## 2026-12-25 (round 1321): Stop repeated Live Link asset submissions after refusal

**Asked:** Keep an unchanged static asset from flooding a connected bridge after repeated rejection.

**Fixed (task 1321, ADR 0055)**
- Live Link retries a refused asset once per peer and keeps the last accepted binding. Independent objects can continue syncing. Changing the geometry gives it another chance. For image-only or receiver-side fixes, apply the preset again or reconnect.

**Checked:** The CPU adapter fixture covers repeated refusals, stale receipts, edits, reconnects and ordered removal. Joined bridge checks remain with the Hub.

<!-- README -->
after: Godot Live Link can replace static compound collision
  Live Link retries a refused static asset once. Edit the geometry, apply the preset again or reconnect to try again (round 1321).

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps
| A bridge could reject the same unchanged asset hundreds of times. (round 1321) | Live Link stops after one retry and continues with independent objects. Reapply the preset to try again. |
