# 1454 Share the macOS release runner with Live Link packaging

- **Status:** in review
- **Authorization:** Owner requested macOS CI repairs on 1.2.5 and 1.2.6
- **Scope:** Release workflow and its existing three-platform bridge checks

## Cause and goal

GitHub cancelled bridge jobs 161282028532 and 161282111181 before assigning a hosted arm64 runner. Retrying the same commits passed. Keep macOS coverage while removing a separate runner request from every release workflow.

## Acceptance

Use the existing macos-15 installer job for the same Python 3.12 archive checks as Windows and Linux. Run the checks directly after checkout on a clean archive. Preserve the Ubuntu-only upload, strict dependencies, release paths, native architectures, signing and permissions. Compare the extracted script to the previous commands, parse the workflow, and verify the three-platform routing and failure propagation. Hosted macOS validation remains required.
