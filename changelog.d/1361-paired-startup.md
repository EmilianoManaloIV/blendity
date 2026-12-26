## 2026-12-26 (round 1361): Allow cold starts in paired room trials

**Asked:** Avoid losing a diagnostic trial when sender startup takes most of a minute.

**Changed (task 1361)**
- Wait up to 180 seconds for verified pairing within the remaining slot budget. Keep the five-second cleanup reserve.

**Checked:** All 17 offline sender tests passed, including a simulated response at 179 seconds and rejection at both the startup and shorter slot limits. Live trials remain with Hub. No geometry changed.
