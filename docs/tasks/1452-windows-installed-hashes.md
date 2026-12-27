# 1452 Record installed Windows editor hashes

- **Status:** in review
- **Authorization:** Hub 1452 for #555 on ed55af817590ee61a592d6616194a8ba8d5f23b1
- **Requirements:** 1141 package provenance
- **Decisions:** use Git Bash sha256sum in the existing Windows installer smoke loop
- **Implementation:** hash1452
- **PR:** Hub integration pending

## Goal and scope

Identify the installed Full editor and the dependency-free Lite executable in the existing Windows job log. Preserve the installer, screenshots, jobs, triggers, uploads and release behavior. Do not add builds or test runs.

## Acceptance criteria

Immediately before each screenshot, hash Blendity-full.exe for full and Blendity.exe for lite in the installed directory. Emit one labeled line per flavor with the executable name and lowercase SHA-256. Fail if the file cannot be read. A reviewer must be able to extract each digest from gh run view --log and bind it to the successful Windows job and checked-out source. Retain the distinction between a log hash and the executable file required by the qualification inventory.

## Verification

Use Git Bash syntax checking and a disposable path with spaces, distinct file contents and a missing file. Check timestamp-prefixed log extraction, workflow scope, fragment and whitespace. Hosted confirmation remains with Hub.
