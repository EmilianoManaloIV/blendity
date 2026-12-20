# 0182: Whole projects and incremental recovery

- **Status:** accepted
- **Date:** 2026-12-19
- **Requirements:** R-01, R-07

## Context
Create, open and save project folders with a manifest, assets, settings and scenes, remember the active scene and expose GitHub setup on entry. Keep incremental recovery points every ten minutes.

## Decision
Use a project-relative manifest. Snapshot dirty authoring state in a bounded rotating project-local recovery directory with atomic publication. Reuse asset files already saved in the project.

## Consequences
Recovery is separate from manual saves. Incomplete writes cannot displace the last good file. Avoid automatic restore over current work.
