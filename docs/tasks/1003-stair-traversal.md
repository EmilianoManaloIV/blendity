# 1003 Primitive stairs and continuous player movement

The owner requested simple Auto Colliders on complex stairs, continuous ascent and descent of all four staircases and an integrated room with all architectural elements. R-01, R-02, Q-03, ADR 0196, 0202, 0204.

Use the evaluated live Blockout with a validated isolated stair preset for deterministic primitive generation. Keep source checks, optional limits, manual overrides, gaps under open stairs and fallback for unsupported combinations. Label approximate spiral shapes. In Play the existing PlayerController directly translates transforms. Allow the explicit kinematic upright capsule configuration to use collision-aware movement and step support with Jolt. Preserve existing control semantics for unmatched configurations. User-facing distances in metres.

Ownership and acceptance
- Hub owns src/scene/colliders.cpp, fitting tests in tests/test_physics.cpp, changes to guides, release fragment, integration builds, scene creation and stakeholder verification.
- Movement worker owns physics_jolt.cpp, physics.h and scene.cpp only. Preserve the PlayerController layout and other behavior. Test worker owns separate movement tests. Route worker owns the scratch runner only. No overlapping writes.
- Verify explicit small budgets, static shape counts, save/reload, headroom, wall blocking, trigger passage, ascent and descent using actual continuous updates, including turns and traversable top and bottom approaches. Test all architecture presets in an editable unified scene. Report sampling limits and any unsupported paths.
