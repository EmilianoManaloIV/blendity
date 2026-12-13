# 0692: Share the editor mesh surface raycast

- **Status:** in review
- **Authorization:** Standing owner approval for in-goal specs and ADRs on 2026-12-04 Pacific, with 41% of weekly usage remaining at dispatch.
- **Requirements:** R-01, R-03, Q-06.
- **Decisions:** None needed for a private common traversal. Preserve existing focus, aim, sketch and surface snapping semantics.
- **Implementation:** Separate planning, test and review roles. Own the two editor implementation units. Coordinate any later test or shared-header edits via the Hub.
- **PR:** [Review targeting main](https://github.com/EmilianoManaloIV/blendity/pulls?q=is%3Apr+head%3Atask%2F0692-shared-editor-raycast).

## Goal

Use one editor mesh traversal for camera focus, light aim and sketch depth, and for surface snapping. Reuse the inverse of the hit object's transform when returning the snap normal.

## Scope

- In: Share current active, visible and blockout filters, posed-mesh triangle traversal and positive nearest-hit rule. Keep snap subtree exclusions and camera-facing world normal. Remove the second inverse for a closer snap hit if exact outputs match.
- Out: New ray acceleration data, output or command changes, BVH changes, changes to direct model picking and vertex snapping, and claimed latency gains without measurement.

## Likely files

- `src/editor/object_snap.cpp` and `src/editor/scene_pick.cpp` for the existing entry points.
- Existing snapping tests, focus or VR tests and posed mesh tests, plus an exact scratch witness when needed.
- `changelog.d/0692-editor-mesh-raycast.md` if retained.

## Acceptance criteria

1. Preserve the same hit point or miss, closest-hit rule and equal-distance traversal order. Compare transformed uniform, nonuniform and mirrored meshes, posed or modified meshes, and inactive, disabled, non-solid and blockout objects. Use the real editor entry points.
2. Preserve the surface-only exclusions, including selected subtrees, normalized camera-facing normal, and input/output values on a miss. Verify saved placement and Undo with a headless mouse or command journey. Focus, aim or sketch depth must keep their existing route when there are no exclusions.
3. Show that the repeated traversal is gone and that a nearer snap hit can reuse its already computed inverse while preserving exact fixed inputs. If claiming a frame improvement, count actual inversions or inspect generated code before running a repeatable paired dense surface-drag test, then confirm sparse and no-hit controls. Structural-only results carry no claimed speedup.
4. Pass the affected editor, modeling, animation and VR groups or record why a bounded focused subset covers an independently passing unchanged group. Build app and tests on Windows and Linux and check editor correctness stress on the combined tree.

## Tests and checks to run

- Use the existing posed-mesh raycast tests and the surface snapping journey as the starting fixtures. Plan an independent tie, exclusion and transform witness before reading the implementation diff.
- Compare raw hit arrays and camera-facing normals between pinned stock and candidate. Inspect that world-parameter and winding behavior match under nonuniform and mirrored transforms.

## Risks and edge cases

- The traversal normalizes a temporary direction only for the bounds test. Triangle tests use an unnormalized local direction so the chosen distance remains a world ray parameter.
- Skip selected subtrees only for surface snapping. Preserve filtering and object/triangle order, repeat-hit precedence, and caller state on a miss.
- Compilers can already eliminate some repeated work. Report source reuse separately from measured executed work.

## Documentation to update

- Record exact output, real input coverage and the retained disposition here. Add a changelog fragment with scoped notes if retained.

## Outcome

Baseline #525 has the same nearest mesh traversal in the two entry points. Surface snapping computes the world inverse once for the local ray, then computes it again when replacing the closest hit. The duplicate was identified by the project coverage audit. No elimination or runtime gain has been verified.

[Surface route](../../src/editor/object_snap.cpp#L27) · [Focus and aim route](../../src/editor/scene_pick.cpp#L74) · [Surface snapping fixture](../../tests/test_modeling.cpp#L2429) · [Posed raycast fixture](../../tests/test_animation.cpp#L14805)

The isolated patch passed independent source review and applies cleanly to the exact #525 and #527 source blobs. It removes 17 net source lines across the existing methods. Source inspection found a separate scene-module raycast that intentionally uses tolerant world-space triangles, different renderer filtering and a distance cap. The new editor-only helper preserves the editor's local triangle and bounds tests instead.

Both stock blobs match the early dcb87f08 audit baseline. The second traversal's baseline spans are `src/editor/scene_pick.cpp:75–90` and `:93–95`. The duplicate inverse's anchor is `src/editor/object_snap.cpp:49`. The two anchors describe different observations. They do not carry accepted coverage credit or a speed claim until the candidate and its real editor routes pass.

The Linux R3 scratch link completed for both variants. Both direct drivers reached Focus and Light Aim, then failed the same recursive Drop position assertion. The partial binary outputs are byte-identical at SHA-256 b22f639d52eeb48177d564bf1bb943f60d4029be226be700927e46e20f612a09. The separate posed-animation tests each passed 13 assertions and produced identical hex-float hit/miss records. The Drop failure prevents a conclusion about the full Editor route or Undo. Preserve both raw receipts and rederive the expected Drop ray and the descendant position at the current viewport before interpreting the failure. Scratch receipt is in 0692-raycast/verification-r3/receipts/proof-r3-a.
The Linux R4 fixture completed every individual route on both variants, including the real Drop, save/reopen and Undo. Exact comparison failed when the two fixtures supplied different Drop rays. Their view rectangles were equal, but the last pixels were (462, 311) and (465, 306). The first 1,005 of 1,270 bytes matched. The differences started at the first unexcluded Drop witness. Each actual placement matched its own geometric expectation with the original tolerance. The next fixture must pin one fixed camera and assert the same ray before crediting exact route parity. Both quick editor stress variants completed 1,500 frames and 2,674 events with zero crashes, stale pictures or missed changes. Receipts are in 0692-raycast/verification-r4/receipts/proof-r4-a and 0692-raycast/verification-r3/receipts/stress-r3-a.
On the exact #528 dependency-free Windows paired release, both variants passed the same ordered cases in animation, editor, modeling, and VR. Every variant passed 6,719, 4,440, 33,135, and 118 assertions respectively. The optional-library groups use their independently sealed package. The fixed-camera raw route remains a separate requirement. Scratch receipt is in 0692-raycast/native-528/runs/native-groups-a/dep/verified.json.

The independent Linux complete groups also passed on both variants with identical ordered cases. Animation recorded 6,723 assertions per variant, editor 4,440, and VR 118. Modeling recorded 33,136 stock and 33,135 candidate assertions with zero failures in both. The group runner verified the same test names and all group results. This evidence is separate from exact fixed-camera placement parity. Scratch receipt is 0692-raycast/verification-r3/receipts/groups-r3-a.

The R5 real editor fixture fixes the SceneCamera before driving the input and checks that one ray reaches both variants. Linux now matches all 1,428 raw raycast bytes, including Focus, Light Aim, recursive Drop placement, save/reopen and Undo. The stock and candidate posed hit/miss records also match. Both Windows release flavors pass the same fixed-camera witness on exact #528 source. The Windows raw hash is shared by dependency-free and optional-library builds. Linux and Windows are independently exact within each platform. The R5 results do not change the earlier R3/R4 evidence. Scratch receipts are in verification-r5/receipts/proof-r5-a and verification-r5/native-fast/runs/fast-proof-a.

The separate exact #530 preflight confirms both reviewed raycast translation units and their recorded project headers can use the sealed #530 flat-normal release object banks. All three ordered product lists remain available on Linux and both Windows flavors. Exact stock replay and a two-object replacement, followed by the joined runtime gates, remain required. No product frame-time claim is made.

The joined #530 paired Linux suites matched their ordered lists and passed with zero failures. Each build ran 4,440 editor, 33,135 modeling, 6,723 animation and 118 VR checks. Both Windows release configurations completed exact product replays. Both joined Linux editor fuzz runs completed 1,500 frames and 2,674 events without crashes, stale pictures or missed changes. Those runs exercised correctness in a shared build interval. Joined Windows R5 direct and posed outputs match in both release configurations. Each posed arm passed 13 checks. Both Windows flavors also passed paired 1,500-frame editor fuzz with no crashes, stale pictures or missed changes. Dependency-free ordered modeling cases matched all 435 names with zero failures. The separately reported totals were 33,135 and 33,137. The source includes checks inside the unchanged round 669 worker poll, but the full logs cannot localize the extra checks. Joined Linux R5 now matches the 1,428-byte reference, including the real Drop, Undo and posed outputs. All 16 independent balanced stock-only and stock/candidate Windows polling controls passed 57 checks apiece. These filtered controls cannot attribute the two-check full-group difference. The optional Windows named suites completed with identical case order and zero failures. Each arm ran 4,466 editor, 35,458 modeling, 6,723 animation and 116 VR checks. No speed claim follows from this structural reuse.
