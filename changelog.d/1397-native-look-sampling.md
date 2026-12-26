## 2026-12-26 (round 1397): Check applied Mansion sampling in native Look

**Asked:** Verify renderer-specific sampling and preserve strict legacy comparisons.

**Added (task 1397)**
- The native sampling policy checks applied Path and URP settings separately. Offline replay binds the records to the original pilot and both shot times. Legacy imports reject conflicting sampler claims.

**Checked:** Python control tests and read-only archived replay. Native compilation, joined verification, temporal shader evidence and visual review remain open.

<!-- tools/README.md -->
append:
- [Native Mansion sampling replay](ll125/visual/frozen.md#native-sampling-replay-for-mansion) checks the frozen controls without a visual verdict.
