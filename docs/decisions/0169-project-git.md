# 0169: Keep project Git and live collaboration separate

- **Status:** accepted under the owner's approved GitHub integration plan
- **Date:** 2026-12-13
- **Requirements:** R-01, Q-06

## Context
Artists need to clone, publish, commit and review project changes from Blendity. Some scene and asset formats cannot combine conflicting edits safely at the file level.

## Decision
- Run installed Git and GitHub CLI from a background worker using fixed operation types and explicit arguments. Keep stdout separate from diagnostic output, bound both, and associate requests and responses with the canonically resolved project and operation ID. Keep credentials in the user-managed GitHub CLI and credential store.
- Bind write operations to the exact project worktree. Accept GitHub.com HTTPS for GitHub operations. Repository inspection and preview may only read data. Apply a controlled Git configuration for operations that could invoke repository hooks, filters, merge drivers or helpers, and reject unsupported repository features at write boundaries. Verify destructive preconditions again before starting.
- Pull uses fast-forward or an explicit local merge. Pause on conflicts and resolve scenes as whole files. Preserve the other version under a user-confirmed unused path when requested. Keep CI status, draft pull requests and Git history separate from the live collaboration revision store.
- Let users confirm remote writes and repository visibility. Start new repositories as private by default. Keep review submissions and PR merges on GitHub.

## Consequences
GitHub CLI is optional for local Git operation. Blendity neither installs it nor manages account tokens. The first release supports GitHub.com and requires external handling for advanced repository features until their execution model is verified. Related tasks are 0740, 0741 and 0742.

[Git status porcelain](https://git-scm.com/docs/git-status) · [GitHub CLI authentication](https://cli.github.com/manual/gh_auth_login) · [CLion GitHub projects](https://www.jetbrains.com/help/clion/manage-projects-hosted-on-github.html)
