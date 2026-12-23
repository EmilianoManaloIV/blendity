# 0977: Explicit collision components in Play

- **Status:** in review
- **Authorization:** Owner requested Unity-style explicit collision components. Hub assigned native runtime and regression tests.
- **Requirements:** R-01, R-02, Q-01, Q-03, Q-04
- **Decisions:** ADR 0196, ADR 0202 and Hub ADR 0204. The owner's explicit-component rule supersedes automatic triangle fallback in Play.

## Scope

Use the enabled single Collider or an enabled valid compound for contacts. Refuse stale compounds without substituting visible geometry. Preserve single component precedence, hidden collision geometry and Blockout piece exclusions. Preserve free Rigidbody motion and kinematic control independently of collision. Keep advanced compounds Jolt-only and preserve the dependency-free simulator's approximate contacts. Leave ragdoll and animation solvers alone.

## Acceptance criteria

1. Unadorned meshes, disabled single or compound components, and stale compounds produce no contacts in either backend. Explicit single and supported compound shapes still collide.
2. Missing or disabled colliders never stop gravity, drag or scripted movement. Disabling an installed collider stops contacts on the next Play step.
3. Update positive controls that previously relied on automatic collision to use an explicit component, keeping their original assertions.
4. Cover no-mesh primitives, disabled colliders, component removal and ordinary and compound opt-in with both native paths.
5. Enabling the first Rigidbody after starting Play, or re-enabling the last one after it was disabled, must restore the Jolt backend even when the previous step had no physics world.

## Files and checks

Change src/scene/physics_jolt.cpp, physics.h, scene.cpp and scene.h. Test in tests/test_physics.cpp and update explicit fixtures in tests/test_assets.cpp and affected animation, Blockout and stress tests in coordination with Hub. Add changelog fragment. Hub runs integrated Windows full and fallback, Linux and related Play controls. No installation, publication, new serialized format or editing UI.
