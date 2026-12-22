# 0988 Adjustable material transitions on Blockout contacts

- **Status** In review
- **Authorization** Owner requested adjustable blending with geometry intact. Hub assigned contact detection, render integration and tests.
- **Requirements** B-02, B-03, B-06
- **Decision** ADR 0207

## Scope and acceptance

Use the generated mesh, face origins and overrides from 0987. On the worker, detect shared edges across different material slots. A positive width in Blockout metres blends both sides. Zero on an explicit side keeps the edge hard. No changes to geometry, UVs, selection or collision. Sharp by default. Show the effect in the material views and native path tracer. Document where the effect stops.

## Verification

Test distinct texture coordinates, half mix, falloff, explicit hard faces, disconnected surfaces, equal materials, unchanged geometry, and render cache invalidation. Run isolated syntax checks and fragment validation. The Hub owns joined builds, runtime tests, stress, independent review and platform checks.

## Evidence

WSL g++ C++17 syntax checks passed for the touched production sources and both test files with the 0987 Blockout sources in isolated scratch. An isolated dependency-free executable linked the real worker, material and texture code and ran tests_round988 from tests/test_blockout_transitions.cpp with 21 checks passing. The two tests use an actual two-tone PNG, a tangent-space PNG on a rotated chart, hard and matching slots, a disconnected edge, and an edited mesh. The editor Bake and Unbake regression in tests/test_blockout.cpp still needs joined execution. Fragment and whitespace checks passed.

## Limits

A crowded junction takes the strongest compatible contact. Propagation through coplanar subdivisions is limited to 64 incoming segments per face, while a face's own contacts are always recorded. Core base, emission, metallic, specular, roughness and mapped normals fade. Secondary coating and anisotropy stay on their assigned side. Bake to Mesh drops the temporary table and Unbake rebuilds it. Bake Textures samples live transitions.
