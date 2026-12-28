# 1452 Record installed Windows editor hashes

- **Status:** in review
- **Authorization:** Hub 1452 for #555 on ed55af817590ee61a592d6616194a8ba8d5f23b1
- **Requirements:** 1141 package provenance
- **Decisions:** use Git Bash sha256sum in the existing Windows installer smoke loop
- **Implementation:** hash1452
- **PR:** Hub integration pending

## Goal and scope

Identify the installed Full editor and the dependency-free Lite executable in the existing Windows job log. Preserve the installer, screenshots, jobs, triggers, artifact names and public release behavior. Do not add builds or test runs.

## Acceptance criteria

Immediately before each screenshot, hash Blendity-full.exe for full and Blendity.exe for lite in the installed directory. Emit one labeled line per flavor with the executable name and lowercase SHA-256. Fail if the file cannot be read. A reviewer must be able to extract each digest from gh run view --log and bind it to the successful Windows job and checked-out source. After the Lite screenshot and before uninstall, copy the installed Blendity.exe to installed-windows-lite/Blendity.exe and verify it against the logged SHA-256. Include only that extra file in the existing installer-windows workflow artifact. Keep it outside dist/installers and leave all public download and publishing globs unchanged. Full remains available in the Windows libraries archive.

## Verification

Use Git Bash syntax checking and a disposable path with spaces, distinct file contents and a missing file. Check timestamp-prefixed log extraction, workflow scope, fragment and whitespace. Check that Full creates no extra copy, Lite matches its logged digest and a corrupted copy fails. Rehearse the unchanged release staging globs with a synthetic artifact tree and confirm no Lite executable reaches the publication directory. Hosted confirmation remains with Hub.
