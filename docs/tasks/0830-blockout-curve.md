# 0830: Bend Blockout pieces along a Curve

- **Status:** in review
- **Authorization:** Owner request to let Blockout objects follow curves as a modifier.
- **Requirements:** R-02, B-01, B-02, B-03, B-05.
- **Decisions:** ADR 0138, ADR 0150, ADR 0177 and task 0774's detached reference pattern.
- **Implementation:** Planning task for geometry and snapshot integration, then independent test engineer and reviewer.
- **PR:** [task/0830-blockout-curve](https://github.com/EmilianoManaloIV/blendity/pulls?q=is%3Apr+head%3Atask%2F0830-blockout-curve)

## Goal
Select a Blockout piece and use the existing Curve modifier to bend its shape along an authored path.

## Scope
- Enable Curve on piece stacks, including architectural operands and opening cutters. Keep the existing assembled mesh modifier route.
- Reuse ordinary Curve axes, tilt, radius and vertex weights. Capture a detached path in piece space.
- Leave opening repeat placement, separate accessories, automatic subdivision and scene formats unchanged.

## Likely files
- Hub owns src/scene/curve.cpp, curve.h, blockout_piece_stack.cpp and .h, blockout.cpp, blockout_object.cpp, src/editor/lessons.cpp and documentation.
- Test engineer owns tests/test_blockout_piece_modifiers.cpp. Reviewer reads the completed diff.

## Acceptance criteria
1. Curve is offered on pieces. A real piece follows a non-straight path like an ordinary mesh, with axis selection and ordered modifiers.
2. A snapshot remains independent of later scene edits. Moving or editing the referenced path changes the next key and geometry. Disabled Curve bypasses the reference.
3. Missing, wrong-kind, self and unusable paths give a Curve diagnostic and a failed live rebuild retains the previous mesh.
4. Exercise an architectural or compound piece and persistence or undo. Existing Array Fit Curve and opening repeats keep their behavior.
5. Keep group weights on referenced mesh inputs. Bend a raised opening about its authored origin before repeating its cutter.
6. Sample only on a worker cache miss and share the sampled path across a preset's operands.

## Tests and checks to run
- Unit filter for Curve, then blockout_piece_modifiers, blockout, blockout_modifiers, blockout_opening_modifiers, animation and editor on Windows and Linux.
- Stress blockout, blockout_piece_modifiers, blockout_opening_modifiers and modifiers_ngon, fragment and coverage audits, independent review and CI.

## Risks and edge cases
Translation matters for deformation. A worker must never follow live scene pointers. Sparse pieces bend only at existing vertices.

## Documentation to update
Learn lesson and changelog.d/0830-blockout-curve.md with README and usability notes.

## Outcome
The test engineer added tests_round830 and the existing Inspector menu check in tests/test_blockout_piece_modifiers.cpp.
The first dependency-free build failed six assertions. Referenced mesh extraction lost group weights, the window
cutter bent about its centre, and the axis comparison rotated the input as well as the axis. The fixes preserve
weights, carry the opening frame for Curve only, and hold the source fixed. The aggregate chain retained this
initial failure. All six groups were rerun on each corrected Windows build using the chain's run_groups.

On 2026-12-18 the six groups above passed 31,984 checks on MSVC 14.51 without libraries, 36,859 with libraries
and 31,997 under Linux. Evidence under C:/blab/curve0830 includes recheck.log, libfinal.log, logs/linux.log,
the 187-check focused run in focus/final.log and all chain audits. The editor created a Path and a Blockout
box with Curve, waited for its mesh and rendered a 960 by 540 image (smoke/log.txt).

Quick stress on Windows built 160 piece and 30 opening cases with zero problems. The piece sweep matched
fdb4a12c for overlaps in each configuration (main-piece vs final-lite, base-libs vs final-stress/blockout_piece_modifiers).
The full-library modifiers_ngon sweep passed 7,902 operations and 102 shapes. The blockout section completed too.
These were functional runs with no timing claim.

Independent code review approved stack blob 861789c6 and test blob 188d8715 after limiting sampled path
lifetime to a worker's current stack, testing cold evaluation after deletion and recording opening limits.
See the linked branch PR for published revision and CI.
