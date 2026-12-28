## 2026-12-26 (round 1373): Wait for Unreal before starting the paired sender

**Asked:** Preserve the sender frame budget through delayed editor startup and distinguish empty editor folders from project data.

**Fixed (task 1373)**
- The disposable Unreal trial waits for editor readiness, checks both peers and accepts only known empty editor directories during evidence verification.

**Checked:** Offline paired controls. Native verification awaits a fresh Hub stage. No product stress workload.
