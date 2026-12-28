## 2026-12-27 (round 1458): Bundle the Windows collaboration license

**Changed:** Windows builds now use a local copy of the upstream plog license.
The staging script verifies the same SHA-256 before including it in the SDK.
An outage at the license host can no longer interrupt this step.

**Checks:** Offline tests cover archive retries, missing or changed notices and cleanup.
