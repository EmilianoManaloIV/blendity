# 0178: Persist Unity Live Link meshes as project assets

- **Status:** accepted under the owner's Live Link asset assignment
- **Date:** 2026-12-19
- **Requirements:** R-06

## Context
The Unity bridge creates temporary meshes from incoming geometry. Users need files in the project to reuse the results across scenes and editor sessions.

## Decision
Store native Unity Mesh assets in a fixed project folder. Preserve the identity of the generated mesh for each linked renderer and LOD. Require evidence of bridge ownership before any update. Keep live deformation in memory and save it after settling or disconnect. Never remove files on remote deletion.

## Consequences
Scenes and other assets can reference the same mesh and will see its updates. A user can duplicate the asset for a frozen copy. Obsolete files remain available for manual cleanup. No sender or protocol change is required.
