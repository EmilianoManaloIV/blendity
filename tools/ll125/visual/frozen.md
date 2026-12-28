# Frozen Mansion proof

Use only in trusted disposable scratch. Preserve the completed pilot directory. From the
visual tools, call `frozen.audit(run, gallery)` with Paths as the 1371 pilot does. It checks
both 1365 transactions, 1366 saves, 1367 application receipts, 1368 sampling and 1369 transfer.
It raises on incomplete or inconsistent inputs. Its JSON report stays blocked pending scene
measurements and Look support. Do not patch values into an old diagnostic.

## Reading sampler controls

By default the control audit writes version 2. Each frame includes a separate
`sampler` record derived from its validated sender and receiver. The same record
appears in the measured diagnostic. The transaction and observations stay at v1.

```json
{
  "version": 2, "policy": "center1-ev0-v1",
  "reference": {"algorithm": "path-center", "samples": 1, "seed_state": "applied", "seed": 1},
  "destination": {"algorithm": "urp-center", "samples": 1, "seed_state": "inapplicable", "seed": null}
}
```

Only the pinned Mansion Mono policy supports these values. Explicit null means
the centered raster has no seed. An absent field, unknown sampler or substitute
number blocks validation. To check a saved report, recompute `frozen.audit(run,
gallery)` and compare the entire result using `urp_evidence.exact`. For a v1
archive use `frozen.audit(run, gallery, version=1)` and preserve the originals.
`visual.validate_sampler_evidence` checks only the nested schema. It cannot
establish provenance, shader clock consumption or visual agreement.

## Optional offline measurement bundle

Use a fresh copy of the pilot's run directory as `raw/mansion/UnityUrp` beside the gallery.
Keep `reference.log` and both entire tick directories. Copy the pilot's `pilot.json`,
`build.json`, `Gallery_mansion_0_Mono.scene` and `card/` into that run copy.
Inside each tick make a new `Mono` directory. The four files below are local to it.

- Copy the pilot's measured `observed.json` as `card.json`. The verifier replays the raw
  card and checks the staged scene against the gallery.
- Use the common identity fields `joined` (full Git SHA), `scene` (mansion), `profile`
  (UnityUrp), `eye` (Mono), `inputs` (pilot input hashes), and `shot` (scheduled pose).
  In `reference.json` add `run` (capture ID), `receipt` (sender.json object), `binary`
  (editor digest), `staged` (pilot scene digest), and observed `hardware` ID.
- Supply independent `reference.observed.json` and `destination.observed.json` with version 1,
  joined SHA in `joined`, the respective sender or receiver object in `receipt`, distinct `observer` IDs,
  measured `card` digest, bound source `materials` ID list, checked `overrides` list (must be
  empty), and observed `landmarks` keyed by stable ID with pixel [x,y] values. Both must
  include material ID `1`. The single Unity slot permits only that ID. Both must
  identify the same distinct integer pixel lists in `probes` for lit, shadow, sky, neutral
  and color. Do not use card coordinates or infer visibility. Missing groups block comparison.

Write `observations.json` with the common identity, frozen 1, locked false, route native,
stage initial at 0 and changed at 66, and `files` mapping names to SHA-256. Combine
`frozen.receipts(run)`, the run-relative names in `frozen.PILOT_FILES` and the four
local names above. Use the existing collect.py raw and out arguments or
`qualify.replay_eye(base, "mansion", "UnityUrp", tick, "Mono", revision)`.
The latter reopens all originals into temporary output and returns the source digest.
The collector writes diagnostic.json, never pair.json. Threshold violations are failures.
Even zero error stays blocked. A raster seed is null and cannot enter the unsigned Look v1
field or match the Path seed. Never assert a lock, hardware exception or human acceptance.

## Native sampling replay for Mansion

In trusted scratch, preserve the pilot directory and its 1126 gallery. Obtain the
joined revision and both SHA-256 digests from the independent build and launcher
records. Use absolute paths. From the repository root, Python alone can verify
the raw inputs, project the controls and report native status `unverified`.

```sh
python -B tools/ll125/visual/look_proof.py "$pilot" "$gallery" \
  --revision "$joined" --editor "$editor_sha" --unity "$unity_sha"
```

For the Hub's next authorized CPU build, compile the helper from the reviewed
tree, record its revision and binary hash independently, then run the same
command with the two extra options below. Use a trusted helper only. The hash
checks identity, and cannot establish the origin of a binary or archive.
On Windows, use the actual .exe filename for both the digest and --native.

```sh
clang++ -std=c++17 tools/ll125/visual/look_probe.cpp src/scene/ll125/ll125_look.cpp -o "$scratch/look_probe"
python -B tools/ll125/visual/look_proof.py "$pilot" "$gallery" \
  --revision "$joined" --editor "$editor_sha" --unity "$unity_sha" \
  --native "$scratch/look_probe" --native-sha "$probe_sha"
```

Python reopens the transaction, images, applied camera and calibration card,
recomputes the archived v1 or v2 report and checks the hashes again after replay.
For each tick (0 and 66) it projects the validated sampler and the actual settings
as sorted compact ASCII JSON. The helper receives a SHA-256 identifier for the
evidence set and four lines in tick order, Path then URP. It compares each
directed pair against the exact native allowlist and echoes the identifier
and records on success. The identifier correlates responses. It is not a
signature. Reject altered, stale, missing or additional lines. A nonzero exit
means no usable proof. Recompute from originals before using any saved report.

This policy is limited to the observed single-sample CPU Embree Path configuration
and the unjittered Ultra URP floating-point pass with post-processing disabled.
The applied camera matrices are verified against the fixture. A nonphysical
camera supplies no measured physical lens. The proof never fabricates one.
Other renderer settings require a separate policy and new evidence.

Even `sampling-controls-only` leaves the result blocked. No locked pair is
exported. Retain the independent material, override, landmark and scene probe
requirements above. To establish temporal consumption, use a future capture with
a visible time-dependent shader on both renderers, matched times and a negative
control varying only the supplied clock. A global value, a changed wall or a
moving editor clock alone cannot establish that the shader used it. Full Look
validation, calibrated measurements, repeat and human review remain separate.
