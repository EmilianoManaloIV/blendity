## 2026-12-27 (round 1452): Record installed Windows editor hashes

**Asked:** Identify both Windows editors tested by the installer smoke check.

**Changed (task 1452)**
- The existing Windows installer check logs the SHA-256 of the installed Full or Lite editor immediately before its screenshot. The Windows workflow artifact also retains the verified Lite executable for review. Release downloads are unchanged.

**Checked:** Local Git Bash controls for both flavors, log extraction, missing files, copy integrity and release staging.
