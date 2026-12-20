## 2026-12-20 (round 846): Inventory editor interactions before the Studio changes

**Asked:** Establish an application-wide baseline for finding tools, understanding disabled controls and checking input routes.

**Added (task 0846)**
- A reproducible source inventory links window and dialog registrations, Hub actions, native pickers, detached tabs, shortcuts, commands and curated palette entries to state domains, possible tests and outstanding checks. The retired Research slot stays visible in the audit.

**Checked:** Four Python tests passed and the generated inventory matched all 528 frozen rows. The Hub's baseline sweep passed seven checks over 2,188 screens with three distinct narrow handles. No production code changed, so this audit has no new stress measurement.

<!-- tools/README.md -->
after: | `test_coverage_map.py` |
| `studio_inventory.py` | Static editor routes with source owners, state, candidate tests and missing evidence. See task 0846 for baseline scope. | `py tools/studio_inventory.py` prints TSV. Use `--check` on the baseline checkout. |
