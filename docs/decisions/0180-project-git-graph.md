# 0180: Version history and GitHub setup

- **Status:** accepted
- **Date:** 2026-12-19
- **Requirements:** R-01, R-07

## Context
Make GitHub linking discoverable when starting a project and draw an interactive branch graph with local and remote refs, merge parents and commit details.

## Decision
Read bounded history on the existing worker using the hardened Git service. Share the setup UI between startup and Version Control, validate before publishing.

## Consequences
Refreshing may be necessary for older commits. Ignore generated recovery files but retain project metadata, scenes and authored assets.
