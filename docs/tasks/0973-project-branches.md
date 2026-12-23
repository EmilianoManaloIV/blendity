# 0973: Project Git branch inventory and tracking checkout

- **Status:** in review
- **Authorization:** Hub assignment for the owner's Git and Repo workflow refinements after #552.
- **Requirements:** R-01, R-07
- **Decisions:** ADR 0180

## Goal

Give the editor an unambiguous branch picker and distinguish an unsupported origin from a missing origin.

## Scope

Extend project_git status and branch listing with typed local and cached origin branches, tracking and checkout eligibility. Use the existing snapshot, repository inspection and clean checkout guards for explicit tracking checkout. Keep network operations and editor code separate.

## Likely files

src/core/project_git.h, src/core/project_git.cpp and tests/test_project_git.cpp.

## Acceptance criteria

1. Identify local and cached origin tips even when short names collide. Omit origin's symbolic default and preserve local-only text output.
2. Expose only supported GitHub URLs. Identify an existing origin without exposing other URLs.
3. Allow explicit tracking checkout from a reviewed origin tip, with no automatic network access or overwrite of an existing local branch. Refuse stale or dirty requests.

## Tests and checks to run

Exercise isolated disk repositories with networking disabled. Include status, checkout, tracking, remote and local collisions, and guarded refusals. Check fragments and whitespace. Hub owns joined native builds and review.

## Risks and edge cases

Do not infer branch ownership from shortened ref names or silently replace a local branch. Unsupported repository layouts still require external Git.

## Evidence

An isolated WSL C++17 harness ran tests/test_project_git.cpp with the production Git, status, command capture, core and net translation units. All 226 checks passed, including removal of a remote tip after review. The test runner used disposable repositories and intercepted network actions. The fragment check passed. Hub verification of the joined editor remains pending.
