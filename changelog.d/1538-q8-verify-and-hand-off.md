## 2026-12-28 (round 1538): Verify both Windows editions after a local update

**Asked:** Check the installed paths and preserve custom files through recovery.

**Added (task 1538)**
- The local verifier checks four bridge descriptor versions and rechecks file hashes before each launch, opens the Hub and a scratch room in each edition, and requests a verified rollback on failure.

**Checked:** Scratch deployments with simulated interactive launches cover success, a replaced Lite executable after Full, startup failure, modified custom files and a damaged backup. Native verification remains with the Hub.
