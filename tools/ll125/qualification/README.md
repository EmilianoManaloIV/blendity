# Joined qualification for 1.2.5

Use Python 3.9+ in an isolated evidence directory. Run these commands with the full path to qualify.py.

    python qualify.py --template > candidate.json
    python qualify.py candidate.json --revision FULL_JOINED_SHA > index.json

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
  observation with a locator into that report. Reports can be shared. Retain raw logs,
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

For these three input rows set report and sha256 to the producer JSON itself.
Run each tool from the joined repository. Keep the command log, source revision,
review and raw files beside the report. Retain diagnostic observations on the
individual case rows. The checker reconciles the following files before counting
any reviewed passes.

| Input | Required report | Conditions |
| --- | --- | --- |
| input/1130 | stdout of python tools/ll125/live/verify.py RUN GALLERY JOINED_SHA | 40 passes with evidence paths and matching joined revision |
| input/1131 | BUNDLE/manifest.json from python tools/ll125/bake_check/check.py BUNDLE | 110 capture routes on the joined revision. A refused route requires a documented exception. |
| input/1132 | stdout of python tools/ll125/visual/visual.py CAPTURES | 110 cells. Inspect every review result and both VR eyes before granting pass. |

A malformed, duplicate or incomplete matrix invalidates its entire group. The
producer statuses constrain each human observation. Visual revision is the
applied scene revision. Verify the build separately against the joined SHA.
A blocked visual cell can only be recorded as unavailable after independent
verification of an optional hardware limitation. Missing files alone never
justify this decision. Keep evidence of the warning and fallback. A failed
measurement cannot be waived. Verify the upstream commands and raw assets
independently, including 1131 frame and offline checks. The index checks matrix
consistency and does not rerun the producers or infer support from a preview.

## Checking the live3 environment change

Use the joined tree containing 1130 audit_driver.py. Run from the repository root
against a completed scratch capture. REVISION is the full tested Git SHA. During
collection, spot check a finished scene. After collection, keep audit.json with
the raw run and compare it against a fresh audit.

    python tools/ll125/qualification/receipts.py ROOT REVISION --scene mansion
    python tools/ll125/live/audit_driver.py ROOT REVISION > ROOT/audit.json
    python tools/ll125/qualification/receipts.py ROOT REVISION > receipts.json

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

    python tools/ll125/live/verify.py NORMALIZED GALLERY REVISION --wire ROOT/wire > live.json

Only the reviewed live.json belongs in input/1130. Neither receipts.json nor
audit.json has the required applied states, local controls or binary lineage.
