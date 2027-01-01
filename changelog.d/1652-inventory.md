## 2026-12-31 (round 1652): UI coverage inventory

**Asked:** Include the missing test groups and the Libraries preference interaction in the UI audit.

**Changed:** The coverage map reads top-level C++ sources, AC123 and LL125 tests. It bounds each witness to its registration and skips multiline raw strings. The registered Libraries fixture requires the enabled click and a positive request check. The 167 verified stale keys leave an empty baseline.

**Checked:** 17 Python tests passed. Both widget gates reported zero gaps across 402 required routes and 222 widget keys. The Hub's Lite run passed 57 checks for the three Libraries layouts.

<!-- tools/README.md -->
append:
## UI coverage inventory (round 1652)

Run `python tools/test_coverage_map.py --check --widget-baseline` to compare exact widget keys with the tracked gaps. Use `--check --widgets` for strict coverage. The map reads literal registrations from the compiled source lists and recognizes selected interaction helpers. Named callbacks, generated registrations, dynamic labels and delegated routes need separate review. Repeated labels share one key. A rectangle lookup can count as a witness. The Libraries preference `Download...` requires the enabled click and request assertion.
