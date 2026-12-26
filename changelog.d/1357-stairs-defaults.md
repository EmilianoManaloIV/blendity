## 2026-12-26 (round 1357): Stairs fit defaults in Auto Colliders

**Asked:** Keep the Inspector and the fit summary consistent when choosing Stairs.

**Fixed (task 1357, ADR 0242)**

- The Stairs preset now treats 0.20 m as the default missed distance. The summary no longer marks it as an edit. Saved distances stay intact.

**Checked:** Focused Windows checks compared both distances for all eight presets. Joined editor checks remain with the Hub.

<!-- README -->
after: - **Inspect Auto Colliders** in the Scene view
  The Stairs preset allows 0.20 m of missed distance and 0.005 m of excess distance (round 1357).

<!-- docs/USABILITY.md -->
after: | A single box closes a doorway.
| The Stairs fit summary marked the default missed distance as an edit. | Choosing Stairs or resetting its fit now shows 0.20 m as the default. Saved fits keep their own distances (round 1357). |
