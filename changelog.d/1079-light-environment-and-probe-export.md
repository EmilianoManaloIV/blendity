## 2026-12-23 (round 1079): Export evaluated lighting for Live Link

**Asked:** Follow moving light arrays, rotated skies and indoor probes.

**Changed (task 1079, ADRs 0116, 0205, 0214)**
- Added optional lighting records for evaluated copies, shadow settings, sky direction and probe influence. Legacy light units carry an explicit assumption.
- Detached native captures fall back to placement alone after movement or revision changes.

**Checked:** Native and receiver checks await coordinated integration.
