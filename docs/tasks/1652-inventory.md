# 1652: UI evidence inventory

- **Status:** in review
- **Authorization:** Owner requested application-wide UI audit.
- **Requirements:** C-02, C-04, R-14
- **Decisions:** ADR 0056, 0085, 0123, 0166
- **Implementation:** Project implementer, Python coverage audit.
- **PR:** Pending Hub review.

## Goal

Find compiled test registrations and show which tests exercise the Libraries preference.

## Scope

- In: source discovery, test boundaries, Libraries evidence and verified stale widget entries.
- Out: product changes, native builds and deployment. The Hub owns those steps.

## Likely files

- `tools/test_coverage_map.py`, `tools/test_test_coverage_map.py`, `tools/widget_coverage_baseline.json`
- This task and `changelog.d/1652-inventory.md`

## Acceptance criteria

1. Include top-level C++ files and AC123 and LL125 sources matching both build lists. Ignore unbuilt files, comments, titles, raw string contents and unrelated bodies.
2. Count the registered enabled Libraries click and positive request check. Keep the confirmation control distinct.
3. Preserve negative checks and remove only independently verified stale entries.

## Tests and checks to run

Run `py -B tools/test_test_coverage_map.py` and `py -B tools/test_coverage_map.py --check` with each of `--widget-baseline` and `--widgets`. Native builds and stress are outside this Python audit.

## Risks and edge cases

The scanner recognizes literal registrations and selected helpers. Named callbacks, generated registrations, conditional compilation, dynamic labels, repeated labels and delegated commands need separate inspection. A static match can represent a rectangle lookup. The Libraries exception requires the enabled click and request assertion.

## Documentation to update

Record the audit and scanner limits in the round fragment for the tools guide.

## Outcome

All 17 Python tests passed. Both gates reported 402 required entries, 222 widget keys and zero gaps across 6,098 registrations. The original 167 keys matched the independent matrix exactly. The 166 controls witnesses use unchanged 1633 sources. The three Libraries tests call `LibraryDownloadTests::check` through `run_editor_tests`. The Hub's Lite run passed 57 checks at the three sizes. The confirmation button `Download` has one separate rectangle witness.

The review fix requires `ed.upd_.want_libs` as a positive term in the post-click conjunction. Seven scratch mutations yielded zero witnesses each. The original fixture retained three, excluding the high-scale confirmation case. Multiline raw strings and top-level sources have dedicated regression checks.

Scratch evidence in `C:/bdwork/coverage1652` includes `verified.csv`, `third.err`, `review-unit.log`, `review.txt`, `review-strict.txt` and `polarity-after.log`. The matrix source is `C:/bdwork/matrix1650/widgets.csv` and the Hub run is `C:/bdwork/audit1650/after.log`. Independent review and publication remain with the Hub.
