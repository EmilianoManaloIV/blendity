## 2026-12-26 (round 1347): Unity volume sandbox dependencies

**Asked:** Resolve missing NUnit references in the disposable volume project.

**Fixed (task 1347)** The volume sandbox now stages Unity Test Framework 1.1.33 alongside the existing Unity 2022 modules, matching Live Link qualification projects.

**Checked:** Offline staging checks the generated dependency list, editor version and recorded manifest hash. Native physical qualification remains with the Hub. No geometry stress path changed.
