# 1438: Reject invalid Blender lightmap charts before publication

- **Status:** in review
- **Authorization:** Hub task 1438, finding 3 in C:/blab/p126/returns/lightchecke9ae.md
- **Requirements:** R-06, Q-03 through Q-06
- **Decisions:** ADR 0055 and existing ll125 atlas transaction. No protocol changes.
- **PR:** Hub integration pending

## Goal and scope
Protect Blender preview and native bake against zero-area UV2 triangles or overlapping interiors. Keep primary UVs, seams, local images, material and previous valid atlas untouched. Scope bridges/blender/blendity_livelink/bulk.py and lightmaps.py, bridges/blender/README.md, tests/artist126/blender and changelog.d/1438-blender-uv2.md.
## Upstream
src/editor/ll125/ll125_bake_adapter.cpp append_owner serializes the same entry.tri_uv corners as the supplied charts. Its page-level prepare_charts call rejects errors before transfer. src/editor/ll125/ll125_charts.cpp inspect checks degeneracy and overlap for supplied charts and padding. Receiver must also check received owner UV2 independently. Keep sender page-wide checks. Do not reject unrelated GLB geometry or modify UV0.
## Acceptance
Validate transmitted corners before staging native resources, and check_uv on native loop triangles including triangulated quads. Validate finite in-domain, reject collapsed, collinear, coincident, nested and crossing triangles regardless of order or winding. Permit shared edges, partial boundary contacts and single points. Avoid unconditional all-pairs and pathological quadratic scans. Use a spatial index or sweep with bounded candidate work and accurate interior predicates. Fail closed with explicit diagnostics on resource limits. No new dependencies.
## Tests
Add CPU regression cases including real bulk.atlas failed replacement with previously valid page/binding, unchanged revision, prior resources and UV0. Exercise valid replacement after rejection, reversed winding, seams, thin triangles and large layouts. Run standalone Python with NumPy, tools/ll125/tests/1119 and existing focused receiver tests. Verify upstream with focused existing CPU chart checks if feasible. Native and joined checks reserved to Hub. Independent test and review required.
## Outcome
The receiver checks transmitted triangles per owner before staging any resources. The native preview and bake paths use Blender's loop triangles. Exact integer orientation on the float32 grid permits boundary contacts. A median-split bounding box tree uses the widest center spread and caps the work at eight million node visits and leaf candidates per owner. The receiver accepts at most 100,000 triangles per owner.

Standalone Blender 5.2 Python with NumPy passed `-B -m unittest discover -s tests/artist126/blender` (37 tests) and `-B -m unittest discover -s tools/ll125/tests/1119` (8 tests). The new `test_atlas_uv.py` exercises two owners sharing a page, failed replacements and retry, reversed corner order, seams, native quad triangulation, thin triangles and shuffled strips. The API doubles cover resource retention and publication. Native execution and joined checks remain with the Hub.

Independent testing (uv_test) added crossing and preview/bake rejection checks. A shuffled 100,000-triangle layout passed and an injected duplicate was rejected. A rational clipping comparison matched 3,000 pairs. The lead independently checked 10,000 randomized pairs with projected intervals, and the final standalone run passed all 91 tests across the receiver and 1115 through 1119. A focused Clang C++17 harness ran tests/ll125/test_1075.cpp against ll125_charts.cpp with an additional all-zero UV2 rejection (163 checks, zero failures). No sender changes. The receiver treats page IDs as content identities and checks each owner separately, allowing identical page data shared between owners.
Independent reviewer uv_review approved after moving the native loop limit before tessellation. Commit and handoff recorded in C:/blab/p126/returns/blender1438.md.
