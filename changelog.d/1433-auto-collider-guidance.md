## 2026-12-26 (round 1433): Find Auto Colliders and review a fit before applying it

**Asked:** Help artists open collision setup and decide when to apply a new fit.

**Fixed (task 1433)**
- The guide and manual show how to open hidden setup, apply a single fit immediately or review selected objects before committing a batch.
- The walkthrough explains saved compound updates, manual regeneration and stair shapes, including direct mesh collision.

**Checked:** Compared the instructions with the Inspector controls and collision timing source. All 15 guide tests passed, including checks that reject obsolete instructions. No runtime behavior changed.

<!-- docs/USABILITY.md -->
after: | A single box closes a doorway.
| The Auto Colliders guide assumed setup was visible and named a missing batch action. | The guide and manual show how to open setup, preview a batch and apply checked fits or cancel (task 1433). |
