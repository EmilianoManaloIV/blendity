## 2026-12-22 (round 1068): Check capture settings before comparing renders

**Asked:** Prevent mismatched Live Link captures from entering image comparisons.

**Added (task 1068, ADR 0216)**
- Check applied settings including per-eye pose, crop, timing, colour conversion and ordered filters. Record candidate feature routes and fallback guidance for eleven destination profiles.

**Checked:** Source inspection of the profile matrix. Native group ll125_1068 and joined editor stress await Hub slots. Hardware support requires separate receiver checks.

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `ll125::compare_look`, `ll125::look_policy` (scene/ll125/ll125_look.cpp) | Check applied capture metadata and identify candidate renderer routes and fallbacks before image analysis | ADR 0216 (task 1068) |
