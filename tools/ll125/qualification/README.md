# Joined qualification for 1.2.5

Run from the tested joined repository with Python 3.10+. Replace E with an
isolated evidence directory and REVISION with the full joined Git SHA.
On Windows use `py -3` in place of `python` if needed.
Use a shell that preserves stdout bytes when redirecting JSON (for example
Git Bash). Generate the template once, fill it in, then run qualification.
An unfilled template must block. Synthetic tests give no joined credit.

    python tools/ll125/qualification/qualify.py --template > E/candidate.json
    python tools/ll125/qualification/qualify.py E/candidate.json --revision REVISION > E/index.json

Only qualification mode with exit 0 and status qualified can proceed to Hub review.
Exit 1 blocks and exit 2 denotes usage errors. Keep the manifest and all files with the index.
Never use this tool to authorize installation or release.

## Preparing the manifest

The Hub transcribes independently checked results into the generated inventory. This is
a human attestation protocol. It checks coverage, consistency and file integrity. It
cannot authenticate identities, inspect arbitrary log semantics or prove a live run.

- Set revision and each row revision to the tested joined Git SHA (40 lowercase hex).
  For each package record its source SHA in revision, relative artifact path in report
  and lowercase SHA-256 of the exact artifact in sha256. Verify the embedded 1.2.5
  versions and provenance against the package-dependencies report. All seven
  artifacts must be distinct. Both editor revisions must match the joined SHA.
- For every row give a relative report path, file sha256, status pass and a specific
  observation with a locator into that report. Resolve paths inside E. See the unique
  profile review rule below. Retain raw logs,
  commands, fixtures and hashes, hardware, versions, timings, observed results,
  limitations and independent review records. For input rows include the producer
  commit in source and distinct author, tester and reviewer identities. Verify commits
  against the joined history. Compare 1124 historical evidence only as a baseline.
- Follow the Hub checks.md stages. Use the same four-way run ID in session across each
  scene, including reconnect traces. Require 1130 live applied results and independent
  1133–1138 verification. Blender checks metadata where appropriate. Require actual
  paired captures and human review for 1132 profiles, and verify 1131 routes including
  local overrides and reopen. A synthetic control or replay cannot establish support.
- Only optional hardware or unsupported renderer routes may use unavailable with
  reason, observed warning, verified fallback and approved_by. Verify eligibility and
  approval with Hub. Never use exceptions for failures, missed tests or supported
  routes. Inspect exceptions separately. Counts overlap across groups.
- Verify 1123 discovery with python tools/ll125/build/check.py and
  python tools/dev/test_shards.py --check --binary PATH for each binary. Cite CI run
  URLs and jobs in retained reports. Require regression and added groups, applicable
  stress, sanitizer, 1139 clean packaging and 1140 documentation. Rehearse 1142
  upgrade and restore on a copy before qualification. Post-install checks stay with Hub.
- List open critical issues under critical. Only an empty array clears the gate.
  Enter prepared_by and independent signed_by. Run once and resolve all errors except
  signoff. The reviewer checks the indexed evidence and enters the emitted digest in
  reviewed_digest. Rerun and retain the signed index with the review record.
  This checksum detects changes after review. It is not a digital signature.
  Recheck after every change and compare package hashes before delivery.

## Required machine reports

For these three producer rows, the commands below use the following example
`report` paths relative to candidate.json. Keep the bake filename manifest.json.
Set `sha256` to the lowercase SHA-256 of that exact nonempty file, including
whitespace and line endings. This differs from the index's review digest.
Each JSON document needs the same top-level `revision` as the candidate.
Keep original files stationary and read-only during review. Retain commands,
logs and independent findings alongside them.

| Input | Report | Required coverage |
| --- | --- | --- |
| input/1130 | live.json | 40 applied live cells with evidence |
| input/1131 | bake/manifest.json | 11 profiles times 10 bake routes |
| input/1132 | visual/gallery.json | 10 scenes times 11 profiles, 506 scheduled eye captures |

Missing, duplicate or unexpected cells invalidate the group. The checker
compares individual results with the corresponding live, bake and profile
rows. Input rows still require pass and independent roles even when a case
has an approved exception.

### Live observations and relay evidence

For a relayed run keep the normalized logs in `strict/`, original observations
in `run/` and relay bytes and connection records in `wire/`, all alongside
the visual report. Use the pinned gallery described below.

    python tools/ll125/live/verify.py E/visual/strict E/visual/gallery REVISION --wire E/visual/wire > E/live.json

Use an absolute path for E. Qualification reruns the pinned verifier with
mandatory wire data, verifies the pinned plan and scene hashes, and checks
all 40 scene, app, status and evidence records.
A matrix directly beside strict/, gallery/ and wire/ also works. Keep only
one strict tree in these two locations. Preserve the paths recorded at capture.
Inspect every evidence path. For live visual collection supply both `--live` and
`--wire` for relayed sessions. Direct non-Blender sessions can omit wire.
Live Blender always requires wire. Preserve the native timestamps and reconnect
windows even when the receiver notices a disconnect after the relay cut.
Never retry a failed relay check as direct or substitute a packet replay.

Match sender, binding, stage, integer sequence, session and peer. For a dropped
receiver use the second connection's peer at `rejoined` and `deleted`, even
though the normalized header retains the first. Blender needs the original
`run/SCENE/blenderN.json` files matching the hashes in
`strict/SCENE/blender.log`. Use 1 initial, 2 changed, 3 isolated,
4 rejoined and 5 deleted. Omit 3 only when Blender is the dropped app.
Keep the original numbering. The native message count must equal the observed
sequence after binding and sync, within that connection's frame count.
Only matching native and logged engine observations establish
`BLENDER_EEVEE` for `BlenderEevee` or `CYCLES` for `BlenderCycles`.

### Bake captures and refusal controls

    python tools/ll125/bake_check/check.py E/bake

Retain the [complete bundle](../bake_check/README.md). Qualification checks
the original `manifest.json` digest, requires `kind` of `capture`, reruns
the joined checker on its parent directory and verifies unchanged manifest
bytes. A demo control, preflight summary or printed counts cannot substitute.
Keep each profile's probe.log and supporting files. Bind each route's
`probe_sha256` to its own probe log. Record receiver version, hardware,
project copy, command, camera, fixture_sha256 and offline_restart true.
Keep before, after and offline 1920 x 1080 frames, sampled patches,
measurements and native, A and B assets even for refusals.

The current probes reject direction and mask import and preview claims.
Verify color and native eligibility against the probe, including partial
updates. For an actual refusal retain the warning in UTF-8 attempt.log
(up to 1 MiB), initial direct counts, unchanged picture and unchanged
assets through offline restart. Record `refused` with fallback `keep` in
the capture. Only an eligible, approved `unavailable` bake row can match it.
Copy warning and fallback exactly and add reason and approved_by. Inspect
previews separately and never count them as proof of import or native baking.

### Scheduled visual captures

Use [collect.py](../visual/collect.py) stdout for input/1132. Its object
contains `revision` and `cells` with frames and eyes. The single-pair
visual.py list and the planning output omit required evidence. Always give
`--out` a fresh, nonexistent directory. For a complete schedule of separately
captured non-live jobs use the following command.

    python tools/ll125/visual/collect.py E/visual/gallery REVISION --raw E/visual/raw --out E/visual/pairs > E/visual/gallery.json

For a separate relayed live run under R with its own gallery, raw, strict,
wire and run directories, check bindings as follows.

    python tools/ll125/visual/collect.py R/gallery REVISION --raw R/raw --out R/pairs --live R/strict --wire R/wire > R/gallery.json

The live flags apply to every job. A single strict trace per scene and app
cannot attest multiple renderer profiles. Expect missing or mismatched jobs
to block that run. The CLI cannot mix live and non-live jobs in one invocation.
Never strip live metadata or splice reports to complete the matrix.
Qualification rebuilds each review result in temporary storage. For observations
with a live link it reads strict/ and, when present, wire/ beside the report.
Retain run/ there for Blender. Keep input/1130 independent of profile review.

- `gallery/SCENE.json` and `gallery/SCENE.scene` must match the pinned 1126
  plans and scene hashes. Follow every tick in order at 60 Hz, including
  Mansion 0 and 66. Use Mono except for VR, which needs Left and Right.
- Keep `raw/SCENE/PROFILE/TICK/EYE/observations.json`, reference.json,
  reference.log, original images and all receiver files listed by
  `collect.receipts`, including native/ for Blender and Godot. Avoid
  redirected paths. Check applied scene revision separately from Git SHA.
  The regenerated result must match, including the frame and time_us.
- For each profile row provide a distinct human review file outside raw/,
  including for exceptions. Use unique SHA-256 values across these reviews,
  eye manifests and reference.json receipts, separate from other row reports.
  Inspect both eyes, applied controls, materials, landmarks and probes.
  Only locked, calibrated native or imported results uniformly at `review` with
  no failures or missing checks can support a reviewed pass.
- The collector exits 1 on blocked or failed cells. Preserve the report.
  Only a cell with every job absent can support a hardware exception.
  Every scheduled eye folder must be absent with the collector's original
  missing observations.json error and all levels blocked. Provide separate
  evidence of eligibility, warning and fallback. Partial jobs, diagnostics
  and failed measurements block qualification. Never remove a failed capture.

#### Migrating visual exceptions

Keep the candidate fields unchanged. Require all ten scenes for each standard
profile. Only Unreal Path tracing can be unavailable for hardware reasons.
For each such scene replace the old free-text review with a distinct JSON file
like this one. Replace the example values and hash the file again in the row.

```json
{
  "key": "profile/Mansion/Unreal/Path tracing",
  "revision": "JOINED_SHA",
  "decision": "hardware-unavailable",
  "hardware": "adapter model and driver",
  "capability": "DXR",
  "probe": {"report": "logs/dxr.log", "sha256": "PROBE_SHA256"},
  "reason": "Adapter lacks DXR",
  "warning": "Path tracing unavailable",
  "fallback": "Lumen",
  "approved_by": "1132 reviewer name"
}
```

Use exactly these fields. Copy revision, reason, warning, fallback and approved_by
verbatim from the row. The input/1132 reviewer must approve independently of the
candidate preparer. Keep a separate nonempty hardware probe log relative to E,
outside the visual raw directory. It cannot duplicate a package, row report,
eye manifest or reference receipt.
Recheck the probe, observed warning and working fallback before signing the new
digest. The tool cannot verify the truth of a hardware claim. A missing renderer
implementation or skipped run never qualifies as a hardware limitation.

For paired Unity URP diagnostics verify display passFormat is
`R8G8B8A8_SRGB` or `B8G8R8A8_SRGB` and linear passFormat equals targetFormat
`R32G32B32A32_SFloat`. Successful decoding with locked false writes
diagnostic.json and stays blocked. It produces no qualifying pair.json.
Independently establish shared clock, exposure, sampling, filters and
display transform before comparison. Never force the lock.

## Checking the live3 environment change

Use the joined tree containing 1130 audit_driver.py. Run from the repository root
with ROOT set to the scratch capture directory. REVISION is the full tested Git SHA. During
collection, spot check a finished scene. After collection, keep audit.json with
the raw run and compare it against a fresh audit.

    python tools/ll125/qualification/receipts.py ROOT REVISION --scene mansion
    python tools/ll125/live/audit_driver.py ROOT REVISION > ROOT/audit.json
    python tools/ll125/qualification/receipts.py ROOT REVISION > E/receipts.json

This check targets the ten gradient gallery scenes. Each scene needs one Unity,
Unreal and Godot session plus two Blender sessions. Check both the explicit
offer and the owner-zero application receipt in each session. A missing offer,
unsent preview, refusal or pending receipt blocks this check. Exit zero means
partial evidence only, including for a single-scene spot check. A legacy world
packet or an acknowledgement cannot establish the appearance of a gradient.

Retain the independently observed native world values and local control hashes.
For full checks, use the [1130 collection guide](../live/README.md). Use separate
folders for the original process logs and normalized JSON traces. Preserve
the original timestamps and real reconnect identities. Missing observations
require a new capture. Never derive receiver values from outbound packets.

Only the reviewed live.json belongs in input/1130. Neither receipts.json nor
audit.json has the required applied states, local controls or binary lineage.
