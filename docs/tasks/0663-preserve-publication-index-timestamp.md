# 0663: Preserve Git's same-timestamp protection when staging a publication

- **Status:** in review
- **Authorization:** Owner approved the draft tasks and ADRs in the Blendity Hub.
- **Requirements:** Review and publication safeguards in AGENTS.md.
- **Decisions:** No new ADR. This restores task 0570's reviewed-snapshot guarantee.
- **Implementation:** Implementer, test engineer and independent code reviewer.
- **PR:** [#512](https://github.com/EmilianoManaloIV/blendity/pull/512), published head `c688c7e3475ae06d91342e5414c05704ea43cf14`.

## Goal

Publish the contents that were staged and reviewed, including an equal-length edit made in the same filesystem timestamp interval as indexing. Remove the associated intermittent failure in the CI local-remote test.

## Scope

- In: How the publication helper copies the locked Git index and the synthetic test covering an equal-length edit and concurrent checkout after lock release.
- Out: GitHub permissions or branch policies, changing the owner merge rule, weakening existing checks or touching owner files. The macOS runner cancellation is handled separately by retrying the hosted job.

## Likely files

- `tools/dev/publish.sh`, private index creation.
- `tools/dev/test_subtree_publish.py`, deterministic same-timestamp local-remote regression.
- `changelog.d/0663-preserve-publication-index-timestamp.md`.

## Acceptance criteria

1. The private index preserves the original timestamp used by Git's racily-clean check. An equal-length same-timestamp edit is captured in the verified and published synthetic blob.
2. Preserve the existing lock, allowlist, owner-folder checks and check against a branch checkout after lock release. Neither a rejected run nor a dry run changes real refs or index state unexpectedly.
3. The deterministic regression fails on the original helper and passes with the fix on Windows through Git Bash and on Linux. Repeat the current synthetic test on fresh remotes and run the repository Git safeguard checks and docs audits.

## Tests and checks to run

- `tools/dev/test_subtree_publish.py` and `tools/dev/test_cleanup_task_branch.py` using synthetic local bare remotes.
- Validate script syntax on Windows and Linux. Repeat the fixture under the platform's normal file-stat behavior.
- Hosted `changes`, `stack`, and documentation CI. Fix or retry separate failures according to their evidence.

## Risks and edge cases

- A coarse filesystem clock can give both file versions the same length and timestamps. An artificial regression may ignore ctime to make the case deterministic. The production helper must keep the workstation's actual Git settings.
- Keep the private index in the existing same-filesystem scratch directory and preserve the original lock and cleanup.

## Documentation to update

- Task evidence and the tooling changelog fragment under ADR 0123.

## Outcome

PR #510's `changes` job failed at the live blob assertion. An unmodified WSL loop reproduced the same failure on its seventh run. A deterministic full workflow used a same-size, same-timestamp edit and a file-only remote. The current copy sent the earlier `synthetic fixture` blob. Preserving the index timestamp sent the expected `reviewed snapshot` blob. Both versions exercised the existing post-lock checkout fixture. Temporary Git configuration was limited to the synthetic regression. [CI job](https://github.com/EmilianoManaloIV/blendity/actions/runs/47087356744/job/144186890826) · [Git's racily-clean index documentation](https://git-scm.com/docs/racy-git)

An alternating repeat of the ordinary fixture passed 40/40 with the original helper and 40/40 with the timestamp-preserving copy. The deterministic two-blob comparison is the regression evidence. [Scratch report](D:/Blendity-agent-scratch/0657/0663-index-evidence/report.log) · [Original blob](D:/Blendity-agent-scratch/0657/0663-index-evidence/plain-deterministic.log) · [Corrected blob](D:/Blendity-agent-scratch/0657/0663-index-evidence/preserved-deterministic.log)

Independent testing reproduced the stale blob on Windows Git Bash and Ubuntu WSL, then passed twice on each platform with the corrected helper. Each repeat used fresh bare remotes for the fixed-timestamp and ordinary-stat fixtures. Bash syntax and branch cleanup safeguards passed on both platforms. The Windows cleanup fixture required an isolated Git environment after an inherited configuration record caused Git to abort. An independent reviewer approved the helper and regression.
