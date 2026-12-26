## 2026-12-25 (round 1294): Include project pairing in Unity replay checks

**Asked:** Check every Unity pairing and preview case during integration.

**Fixed (task 1294)**
- The runner now expects all 48 cases. Only the two previously identified rendering and environment checks may be omitted in the headless runner.

**Checked:** Seven offline checks passed against the current C# tests, including rejection of each missing case and each unauthorized skip.
