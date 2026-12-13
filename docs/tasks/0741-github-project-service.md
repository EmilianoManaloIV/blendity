# 0741: GitHub project service

- **Status:** in review
- **Authorization:** owner approved the GitHub editor plan, Git and PRs, and safe whole-file scene resolution.
- **Requirements:** R-01, Q-06
- **Decisions:** ADR 0169
- **Implementation:** implementer, followed by independent test engineer and reviewer
- **PR:** pending

## Goal
Sign in, clone or publish a project, and inspect or create GitHub pull requests from Blendity.

## Scope
GitHub.com account, HTTPS clone, private-by-default publish, PR listing and details, checks, and explicit draft creation. Opens browser for submitting reviews and merging.

## Likely files
`src/core/project_github.*`, integration tests and a scratch live-service check.

## Acceptance criteria
1. Reuse external GitHub CLI credentials without reading or storing their tokens. Local Git continues to work when GitHub CLI is absent.
2. Clone to a new or empty destination and publish only after the user confirms the owner, repository, visibility and initial files. Report any partial creation so retry cannot create a second repository.
3. List PRs and show descriptions, commits, changed files and check states. Submit an explicit draft PR for a pushed branch. On an ambiguous response, look up the matching PR before offering retry.
4. Test signed-out, missing tooling, permission failure, private publishing, existing remotes and duplicate draft creation with fixtures. Verify against an authorized disposable GitHub repository.

## Tests and checks to run
Run focused tests, the affected groups and editor on Windows and Linux, the relevant editor and responsiveness checks, and full hosted CI including macOS. Run in scratch project folders.

## Risks and edge cases
Bind operations to a normalized GitHub.com repository and an explicit account. Sanitize command errors, reject unsupported remote schemes and render returned descriptions as data.

## Documentation to update
Add a task changelog fragment and corresponding README, architecture or usability entries through the fragment workflow. Update the guide and Learn for user-facing changes.

## Outcome
The service entry point is `bl::project_github::execute` in `src/core/project_github.h`. The caller owns the worker, cancellation flag, operation ID and canonical project association. The UI and guide belong to 0742. The shared command runner and joined build registration belong to the Hub.

- **Account.** The account request uses only the login from the active GitHub CLI session. For browser sign-in, show the fixed command in `browser_login` and refresh after the user completes it in their terminal. Credential prompts, device codes and tokens stay with GitHub CLI. See [gh auth login](https://cli.github.com/manual/gh_auth_login).
- **Clone.** Git runs in the verified empty destination with ancestor discovery bounded at the parent, per-command configuration and a host-scoped installed GitHub CLI credential helper. It disables redirects, recursive submodule checkout, hooks and templates. Failures preserve the destination for inspection. See [git clone](https://git-scm.com/docs/git-clone), [Git environment](https://git-scm.com/docs/git) and [credential helpers](https://git-scm.com/docs/gitcredentials).
- **Private creation.** PreparePublish reads the exact checkout root, requires no existing remotes and lists all tracked paths at a full commit ID (20,000-path review limit). PreparePublish and CreatePrivate each require a nonempty initial commit with only regular files. They inspect the stored commit for parent headers and parse every typed tree entry. Shallow history cannot conceal a parent, and symbolic links and submodule entries stop publication. CreatePrivate also rechecks the reviewed HEAD and active account. It supplies the explicit owner and name, private visibility, and verifies the emitted URL before returning PushRequired. An uncertain outcome returns VerifyRemote for that exact destination. GitHub CLI 2.102.0 resolves the named owner and sends its node ID for this plain, empty-repository creation. Its installed help lacks SHA-256 repository creation, so this operation rejects SHA-256 checkouts. See [git cat-file](https://git-scm.com/docs/git-cat-file), [git ls-tree](https://git-scm.com/docs/git-ls-tree), [gh repo create](https://cli.github.com/manual/gh_repo_create) and [v2.102.0 repoCreate](https://github.com/cli/cli/blob/v2.102.0/pkg/cmd/repo/create/http.go).
- **Pull requests.** The service treats remote descriptions as data, bounds output, shows up to 100 open requests and indicates when GitHub CLI detail limits are reached. Draft requires the exact project root, matching HTTPS origin, confirmed account and a pushed head in the selected repository. The service rejects a moved repository, validates returned URLs and submits the draft against its immutable repository node ID. The mutation response must match the selected base and head repositories. Lookup checks the open request's base, head and fork status before creation and again on ambiguous results. See [gh pr list](https://cli.github.com/manual/gh_pr_list), [gh pr view](https://cli.github.com/manual/gh_pr_view), [GitHub global node IDs](https://docs.github.com/en/graphql/guides/using-global-node-ids), [raw GraphQL variables](https://cli.github.com/manual/gh_api), and [v2.102.0 detail query limits](https://github.com/cli/cli/blob/v2.102.0/api/query_builder.go).

### Verification

The focused test group is `run_project_github_tests` in `tests/test_project_github.cpp`. Ten focused fixtures passed all 113 checks on both Windows (MSVC 14.51) and WSL Ubuntu (GCC 15.2). Both binaries linked the Hub command runner. The scratch build logs are `build/0741-focused/hub_build.log` and `build/0741-focused/linux.log`. The changelog fragment passed `py tools/dev/changelog.py check`. Installed-tool verification uses Git 2.54.0.windows.1 and GitHub CLI 2.102.0. A Windows scratch repository with one committed file returned that file and its HEAD. The Windows scratch driver also verified active-account refresh, 31 open PRs in EmilianoManaloIV/blendity, and PR 537 details with a limit notice. A public clone of octocat/Hello-World into a new scratch directory returned HEAD `7fd1a60b01f91b314f59955a4e4d4e80d8edf11d`, the requested origin URL and the tracked README. A follow-up Windows smoke accepted the one-file root commit and rejected both a two-commit repository and a one-deep local clone of its tip after removing origin. The latter appeared parentless to rev-list while its stored commit named the parent. The scratch driver exposes read-only GitHub operations and clone.

Independent source and fixture review approved the candidate after the project-root, repository-identity, private destination and empty check-rollup fixes. The Hub owns integration and final review.

Live private repository and draft creation require an authorized disposable GitHub repository. Joined app/editor checks, hosted CI, publication and the documentation fold belong to the Hub.
