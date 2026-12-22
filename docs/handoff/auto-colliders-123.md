# Auto Colliders 1.2.3 readiness

**Pending.** No joined SHA or verified release artifacts have been supplied to 0970.
Windows, Linux, macOS, all receivers, stress, upgrade, rollback, manuals and
joined review remain unverified. The 1.2.2 candidate and its installation
results belong to a separate run.

## Start a record

Use a clean joined checkout and a fresh scratch directory for each SHA. Keep
the JSON and logs outside Git. In PowerShell with a new scratch directory
in $scratch, run these commands from the repository root.

```powershell
$sha = git rev-parse --verify HEAD
$record = Join-Path $scratch "$sha.json"
py -3 -B tools/ac123/report.py --init $sha | Out-File -Encoding utf8 -NoClobber $record
# Fill the record and collect the original build outputs before validation.
py -3 -B tools/ac123/report.py $record --revision (git rev-parse --verify HEAD) --artifacts $scratch
```

Creation only produces a blank checklist. Validation returns 0 for complete
records, 1 for blockers and 2 for input or usage errors. Archive stdout,
stderr and exit status alongside the record. Recreate it on any change of
joined revision. Never bulk relabel old results.

## Collect evidence

Keep the generated keys and string types. Each revision binds the observation
or receipt reconciliation to the joined SHA. Use pending until observed,
skipped with a reason for an unavailable run, fail with reason and log for
a mismatch, and pass only with evidence. Use a permanent run URL or log path
with section and command. Preserve failed attempts and limitations in those
logs. Every non-pass blocks completion.

- For 0932 through 0970 record each worker's full candidate SHA and distinct
  test and review actor IDs. Check both receipts against the integrated diff
  and cite their verdicts. Repeat independent testing and review on the exact
  joined candidate. Resolve changes requested before marking review passed.
- Record device, OS, build ID and configuration. From clean outputs run full
  and fallback on Windows, Linux and macOS, exercise packages and launches,
  and attach CI results. Use disposable installations and project copies.
  Inventory the accepted prior installation and sample saves, upgrade and
  reopen legacy colliders, then restore the prior package and backups. Compare
  restored file hashes, settings and reopened scenes against the inventory.
  Record differences and fail incomplete recovery.
- For 0967 attach replay.py JSON and traces for geometry, editing, Jolt,
  fallback and each receiver. Check revision and issues per runtime. Map
  unverified to pending or skipped. Record exact bridge version or source
  commit, protocol and runtime build. Require Unity 2022 and 6 separately,
  Godot and Unreal native observations including reconnect and removal.
  Blender verifies metadata only. Reader and sender success cannot establish
  runtime success.
- For 0968 attach stress ac123 and session logs, compare.py JSON, accepted
  baseline identity, matched fixtures, build settings and hardware. Record
  the disposition of each investigation flag or cite a clean comparison.
  Keep unresolved regressions open. The Hub schedules exclusive timings.
- For 0969 check the Auto Colliders guide, lesson, capability matrix and
  rendered manuals. Cite an independent first-use run for the doorway, prop,
  stairs and unsupported delivery paths.

## Verify files

Use the nine original 1.2.3 filenames from the generated record, following
[release packaging](../../.github/workflows/release.yml) before
[publication renaming](../../packaging/publish_release.sh). Supply lowercase
SHA256 from the producing job and cite the manifest for each installer,
Linux archive, library bundle and PDF. Validation streams each passing file
from the artifact directory (defaults to the record directory). Keep earlier
versions and development builds separate. Never rename them to fill gaps.

The tool checks structure, declared identities and bytes. The Hub must check
log contents, package provenance, actor independence and the reviewed changes
against Git. Completion grants no merge, installation or publication authority.

## Repeatable negative checks

Generate a fresh record. Expect 121 pending checks and exit 1. Mark
windows.install failed using status fail and linux.rollback skipped, each
with a distinct reason and log. Verify both reasons appear together.
Change the expected SHA and verify rejection. In a scratch copy of a complete
record, append one byte to a PDF and verify its SHA256 mismatch blocks completion.
