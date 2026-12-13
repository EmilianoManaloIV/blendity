# tools/dev: the round workflow's scripts

The scripts the AI sessions (and anyone repeating a round by hand) use to take a change from the dependency-free tree to a
stacked pull request. They lived in a session's scratch folder until round 446; they are kept here so a new session
finds them. Nothing here is built or shipped.

Every path is a setting at the top of a script, overridable by environment variables:

| Setting | Environment | Default (the development machine's) |
|---|---|---|
| The dependency-free tree | `BL_W` | `W:/blendity` |
| The Blender-libraries clone | `BL_MAIN` | Choose a distinct, non-overlapping Blendity scratch checkout for `chain.sh` and `copy_w_to_main.py`. The original subtree publisher uses the checkout named by `BL_MAIN`. |
| The Linux worktree under WSL | `BL_WSL_TREE` | Choose the candidate scratch checkout's WSL path before running `chain.sh`. |
| Unity (for the SideRail comparison) | `BL_UNITY` | `C:/Program Files/Unity/Hub/Editor/2022.3.22f1/Editor/Unity.exe` |
| SideRail's Blendity copy | `BL_SIDERAIL` | `C:/Users/trick/Downloads/SideRail Blendity` |
| A project holding the imported avatar (`POSING=1`) | `BL_SHINANO` | `C:/bltest399/default_project` |
| The avatar's Unity package (`POSING=1`) | `BL_SHINANO_PACKAGE` | `C:/Users/trick/Downloads/Shinano_ver1.02/Shinano_ver1.02/Shinano.unitypackage` |
| A prop of the world to move (`POSING=1`) | `BL_POSING_PROP` | `Stool` |

## The scripts

| Script | What it does |
|---|---|
| `chain.sh` | One round's verification: builds the dependency-free tree's tests and stress, copies the change into the libraries clone (`copy_w_to_main.py`), builds its tests, app and stress, runs both suites (`tools/run_suites.py`), the Linux build and suite under WSL, and the audits. `LMQ=1` adds the bake-quality section, `SIDERAIL=1` the SideRail comparison against Unity (with `--pages --noise`: the lightmap pages object by object, and a second bake at `lighting seed 1` for the bake's grain and blotch, round 463). `POSING=1` adds the posing stage (round 468): the stress sections `posing` and `animation` through `tools/perf_suite.py --check` against the committed baseline, then `tools/bench_world.py --posing` on the avatar alone, the world alone and the avatar standing in the world, each on a copy the tool makes under the logs' folder (the projects are never written) - timed, so nothing else may build or run meanwhile. `TEST_GROUPS="a,b"` (round 493, ADR 0134) runs only those test groups and `editor` in the three suites, one process and test folder a group, and names a group that fails or crashes (`GROUP FAILED:`; a name that is no group stops the chain after the first build); its check counts are the named groups' only - write the groups beside them, the whole suite's count is CI's; without it every group runs (not `GROUPS`: bash keeps that name for the user's group ids). `BL_W=C:/candidate BL_MAIN=C:/libraries BL_WSL_TREE=/mnt/c/candidate BLENDITY_LIBDIR=C:/bundle/windows_x64 TAG=NNN OUT=C:/blsuitesNNN bash tools/dev/chain.sh`; its logs go to `C:/blcmpNNN/` (never the drive's root: a failed redirect there means the chain never runs). Run from the project root in Git Bash with the hub reservations in `docs/handoff/MACHINE.md`. Set `BLENDITY_LIBDIR` to the Windows Blender bundle containing `tbb/include` and `tbb/lib/tbb12.lib`, or leave it unset when the bundle is adjacent to the libraries checkout at `../blender/lib/windows_x64`. The chain verifies the Windows build modes and exits nonzero on a failed stage. A running `Blendity.exe` is renamed aside, never closed. |
| `publish.sh` | Commits the libraries clone's tree on its local branch, then the `blendity/` subtree onto `BASE` on GitHub as `BRANCH`, and opens the pull request against `main` (`BASE` only picks the parent commit). `BRANCH= BASE= MSG=<commit message file> PR=<body file> TITLE= bash publish.sh`. `GH` selects the GitHub CLI. The publisher stages in an isolated index and requires a task branch. It refuses staged owner files, machine-local Claude files in the final subtree, and experiment hooks without changing the original index. `test_subtree_publish.py` exercises the machine-local checks and the captured subtree on a local bare remote. |
| `stack_check.sh` | The stack guarantee (the owner, 2026-11-08): merging the top pull request of a stack merges every one below it. Lists each stack (open PRs sharing commits not on `main`) and fails one with more than one top; `FIX=1` merges a stack's stray heads into its newest PR's branch (a merge commit, pushed). An integration PR (head `integration/<n>`) is the one allowed top over several stacks: each stack it carries must be in it up to the stack's own top, a stack it holds only part of is noted while that stack's top is not green and fails once it is (`integrate.sh` repairs it), a stack wholly outside it is only noted. Run from the libraries clone after every publish and every push to a PR branch; `.github/workflows/stack.yml` runs the same check on every pull request. |
| `integrate.sh` | Builds the integration PR on `main` from stack tops whose required jobs (`windows`, `linux`, `macos`, `linux-sanitizers`) are green (ADR 0132). It uses `git merge-tree` to create merge commits without touching a working tree, then pushes `integration/<n>` and opens a PR using the [PR template](../../.github/pull_request_template.md) sections. A later run continues the branch by fast-forward and refreshes its generated stack summary, including carried PRs and omission reasons. Add manual evidence or notes outside the marked stack summary. `CHECK=1` reports the proposed merges and conflicts without pushing or editing a PR. A conflict stops the run before the push and names the two PRs. Settle conflicts between PRs by hand on the integration branch or leave a stack out with `SKIP="372"`. `NEW=1` starts the next number from `main`. The owner reviews and merges the PR. |
| `cleanup_task_branch.py` | The hub verifies a same-repository PR merged into `main` and matches its recorded head against the current remote `task/*` ref. Add `--delete` to delete the verified ref with an exact old-OID check. `test_cleanup_task_branch.py` exercises the helper using synthetic PRs and a local bare remote. |
| `stack_lib.sh` | What the two share (sourced): the open PRs (`GH` names the gh to call), their grouping into stacks, each stack's tops. |
| `stack_selftest.sh` | Their self-test, on a throwaway repository with a local bare origin and a stand-in gh (never GitHub). The `stack` CI job runs it. |
| `copy_w_to_main.py` | The dependency-free tree's changes (against HEAD) into the libraries clone, checked byte for byte. |
| `patchlib.py` | `patch(path, [(old, new)])`: each old text must occur exactly once; newlines kept. The rounds' patch scripts import it (write them with an editor, not a shell heredoc: heredocs drop backslashes). |
| `fill_checks.py` | Fills a round's `CHECKS_*` placeholders in its changelog fragment (`changelog.d/`) and extra files from a chain's numbers. README's count is the fold's. |
| `changelog.py` | Changelog fragments (ADR 0123): `check` validates `changelog.d/`; `fold --checks LIBS TESTS` puts the fragments into `CHANGELOG.md` (highest round first) and their edits into `README.md` and the shared docs (`docs/USABILITY.md`, `tools/README.md`, `docs/ARCHITECTURE.md`, `docs/PERFORMANCE.md`: `after:`, `replace:` / `with:`, `append:`), sets the count and deletes them, all or nothing (`--dry-run`); `same-render OLD NEW` compares two READMEs as they render; `--self-test` runs its cases in temporary folders. Format: `changelog.d/README.md`. |
| `docs_check.sh` | Fails when one of a branch's own commits edits `CHANGELOG.md`, `README.md` or a shared doc without a `Docs-fold: yes` trailer (for the shared docs: commits dated after the rule reached `main`), and runs `changelog.py check`. `bash docs_check.sh [BASE [HEAD]]`; the `docs-fragments` job (`.github/workflows/docs.yml`) runs it on every PR, `stack_check.sh` reports it for every open PR. |
| `test_shards.py` | CI's sanitizer shards and its no-build rule (round 492, ADR 0133): the table of which test groups each of the six shards runs, with the minutes it was balanced by. `--shard N` prints a shard's `--group` list, `--matrix` the shard numbers for the workflow, `--check [--binary <blendity_tests>]` fails when a test group is in no shard or in two (a new group must be added to `SHARDS`), `--needs-build FILE` answers whether a list of changed paths needs a build (only documents nothing reads do not), `--self-test` runs its cases. |
| `views.py` | Pass 18's view rows: Shinano's Scene view (and Scene + Game) and 50,000 cubes' Scene view, windowed on the card through `tools/bench_world.py` (`BL_SHINANO` names the project holding the imported prefab). `py tools/dev/views.py <Blendity.exe> <out dir> [label]`. Run it with nothing else building. |
| `siderail_stations.json` | The four SideRail camera stations the bake comparison renders (`tools/unity_compare.py world ...`). |
| `dircompare.py` | Unity's direction maps against a Blendity bake's direction pages (the length's spread over lit texels, round 427 / 438). |
| `check_codex_config.py` | Validates the named agent TOMLs and literal deny prefixes in the lightweight build workflow without executing the commands. |

The chain runs `py tools/test_coverage_map.py --check --widget-baseline`. It fails on any uncovered required route
or a difference from the exact widget keys in [the tracked baseline](../widget_coverage_baseline.json). When a known
widget gains coverage or is removed, delete its entry. Review any additions to the baseline explicitly. Run
`py tools/test_coverage_map.py --check --widgets` to fail on every uncovered widget.

## Rules the scripts assume
- Never run Python from standard input (`py -`): it waits for input that never comes. Write a file and run it.
- A round runs its own test groups and `editor` locally (`TEST_GROUPS`), on Windows and Linux; the whole suite is
  CI's (ADR 0134). Its groups: those whose tests it changed and those that test the code it changed, code behind a
  `BL_WITH_*` switch included (CI builds without the libraries). A round that cannot name its groups runs everything. A timed run (a measurement, a timed bake,
  `POSING=1`) takes a slot from the hub first. See [machine limits](../../docs/handoff/MACHINE.md).
- One round, one commit and one pull request, against `main`, its commit on the previous round's (the newest PR carries
  every open one: `stack_check.sh`); CI checked once per push; the owner
  reviews before anything is merged.
- For AI-assisted stack repair or integration, pass `BL_AI_COAUTHOR` with the actual tool's name and email.
  The scripts use it for commit attribution and integration PR disclosure.
- When several stacks are green at once, `integrate.sh` builds the one PR the owner merges (ADR 0132); each PR can
  still be merged on its own. Check first with `CHECK=1`. If the final body check detects an edit or fails to read
  the body, the script reports whether it already pushed the branch and skips the description edit. Run it
  again to refresh from the latest description.
- A round never edits `CHANGELOG.md`, `README.md`, `docs/USABILITY.md`, `tools/README.md`, `docs/ARCHITECTURE.md` or
  `docs/PERFORMANCE.md` (ADR 0123): its entry, and any line for those files, go in
  `changelog.d/<round>-<slug>.md`. The pass write-up runs `py tools/dev/changelog.py fold --checks LIBS TESTS` after
  the pass's PRs have merged into `main`, and commits the result with a `Docs-fold: yes` trailer. The hub runs one
  write-up (one fold) at a time; a pass without a write-up gets a one-commit fold PR.
- See `docs/PERFORMANCE.md` and the round specs in `docs/tasks/` for what each round measured.
