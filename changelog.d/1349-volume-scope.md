## 2026-12-26 (round 1349): Volume probe scene identity and Unreal callbacks

**Asked:** Let four-engine volume diagnostics progress through Unreal observation.

**Fixed (task 1349)** Each disposable sender project now has separate identities for its saved scene and any copied input. The Unreal probe skips nested ticks during observation and resumes on the next tick.

**Checked:** CPU launcher and callback regressions cover scratch isolation and error handling. Physical runs remain with the Hub. No geometry stress path changed.
