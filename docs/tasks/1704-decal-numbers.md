# 1704: Portable decal numbers

- **Status:** in review
- **Authorization:** Owner requested release repairs after failed checks.
- **Requirements:** Cross-platform editor, decal controls
- **Decisions:** Existing C++17 compatibility and bundled fast_float. No new dependency.
- **Implementation:** Implementer, Hub owns builds and publication
- **PR:** #557

## Goal
Repair the macOS build failure from floating-point `from_chars` in `src/editor/decal_ui.cpp` (Actions job 164336677103).

## Scope
- In: numeric decal settings and command regression tests.
- Out: target ID matching, mesh generation and other console commands.

## Likely files
| Owner | Files |
|---|---|
| Implementer | `src/editor/decal_ui.cpp`, `tests/test_decal_editor.cpp`, `changelog.d/1704-decal-numbers.md` and this spec |
| Hub | Builds and publication |

## Acceptance criteria
1. Use a portable floating-point parser. Preserve locale-independent decimals, exponents, negative layers and full-token and range checks.
2. Reject empty input, whitespace, plus prefix, hex, nonfinite values, overflow, underflow to zero, trailing junk and fractional integer settings without changing the decal.
3. Keep integer ID parsing unchanged. Exercise the editor command and verify the macOS build.

## Tests and checks to run
Run the 1704 regression, `decal_editor` and editor on the joined builds and verify macOS on CI. No geometry stress applies to this parser change.

## Risks and edge cases
Check quoted whitespace, signed exponents, underflow, negative layer values and second-argument failures in `decal size`. Check the original decimal digits and exponent before rounding, including fractions that round to a whole number in double precision.

## Documentation to update
`changelog.d/1704-decal-numbers.md`. No new interface or architectural decision.

## Outcome
The editor uses the bundled parser already used in `src/editor/vg124/inspector.cpp` and `src/editor/ac123/inspector.cpp`. The parser checks overflow and underflow in `extern/fast_float/fast_float.h` and uses a decimal point independent of the system locale. The new test exercises valid settings, rejected settings and the undo count. Windows Full and Linux each passed 6,186 decal editor checks (win1704.log and audit1650/linux1704.log). An independent decimal comparison matched 2,652 cases. macOS CI remains pending.
