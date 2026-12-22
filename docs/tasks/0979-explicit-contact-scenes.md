# 0979: Declare contact geometry in Play and stress scenes

- **Status:** in review
- **Authorization:** Owner requires an enabled Collider or Compound Collider for collision.
- **Requirements:** R-09, Q-03
- **Decisions:** ADR 0204

## Scope

Update existing test scenes for Blockout, animation and stress to declare their intended contact shapes. Preserve the measurements for real collisions, floor holes, stacked bodies, hidden source meshes and posed geometry. Real projects receive no automatic components.

## Acceptance

Exercise Play with explicit floors and moving boxes in the affected test groups. Keep existing geometric thresholds. Verify that component-free or disabled objects have no contacts under 0977. Record the migration decision and limitations.
