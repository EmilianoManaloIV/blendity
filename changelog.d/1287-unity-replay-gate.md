## 2026-12-25 (round 1287): Validate headless Unity replay results

**Asked:** Distinguish known headless omissions from Unity replay failures.

**Fixed (task 1287)**
- The scratch runner checks all 44 current replay cases and lists the graphics and environment checks separately when Unity ignores them for their expected reasons. The SDK runner still requires a full pass.

**Checked:** Seven offline tests passed, including a comparison against the C# fixture. A saved URP report with 42 passes and two expected skips qualified for headless replay. Failed and incomplete reports were rejected. This check covers XML parsing only.
