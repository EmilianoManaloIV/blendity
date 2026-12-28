# 1117: Blender material translation

- **Status:** in review
- **Authorization:** owner approved 1.2.5 plan, base 439a18a3
- **Requirements:** R-05 shader rendering, R-06 Blender interchange, R-10 preserve filters, R-11 preserve lighting, Q-03 through Q-06
- **Decisions:** ADR 0215 (1067 proposal), 0123, 0134
- **Implementation:** 1117 implementer
- **PR:** Hub integration

## Goal
Preview sender surfaces on an isolated Blender object and recover the exact local shader graph.

## Scope
- In scope are validated v1 maps, editable Principled and stylized previews, explicit fallbacks and reversible object slots.
- Dispatcher, image decoding, legacy peers, lighting and project settings stay with their owners.

## Likely files
- bridges/blender/blendity_livelink/surfaces.py
- tools/ll125/tests/1117/

## Acceptance criteria
1. Route linear packed RGBA, UV transforms, tangent signs, alpha threshold, masked detail, emission and signed displacement correctly.
2. Report unsupported procedural and seam inputs. Reject invalid descriptors before changing slots.
3. Restore hand edits and preserve new overrides and shared mesh users. Compare an isolated tile in EEVEE and Cycles.

## Tests and checks to run
CPU descriptor and recovery tests, then Hub Blender background tile and joined sender/receiver checks. Hub owns platform suites, responsiveness and CI.

## Risks and edge cases
Use prepared images, bounded node construction on explicit preview and one reversible swap. Avoid image setting edits, automatic baking or changes to authored nodes.

## Documentation to update
changelog.d/1117-blender-material-translation.md

## Outcome
Implemented the preview API and negotiated staging in surfaces.py. Run py -B tools/ll125/tests/1117/test_surface.py (nine CPU checks) and py -B tools/dev/changelog.py check. Independent CPU testing caught missing constant seam diagnostics and ignored disabled base alpha. Both cases passed after correction. Review also identified premature replacement by invalid procedural descriptors and missing unlit constant warnings. Regression checks now cover both. A local 1115 Session dispatch accepted a bound descriptor and rejected a stale session.

Hub must run blender --background --factory-startup --python-exit-code 1 --python tools/ll125/tests/1117/blender_tile.py on an isolated installation. The fixture checks graph routing and compares an unlit center pixel across EEVEE and Cycles, then checks the hand-authored graph and shared mesh. This does not establish lit parity. Sender serialization, image preparation, consumer capture, reopen, performance and platform evidence remain joined checks. Toon, occlusion and bump are preview approximations. Supply baked color for contact blends and procedures, and pre-apply source factors to bound textures.
