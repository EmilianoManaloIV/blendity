# Frozen Mansion transaction v1

Use only in a new trusted local scratch directory supplied out of band. Run one
static mono shot in `0/`, edit the west wall while retaining the bake, then
capture `66/` on the same connection. The pilot creates both empty directories.
Never resume a partial run. Use fresh capture IDs on every repeat.

## Exchange

Each phase file is a flat UTF-8 JSON object without BOM, at most 16 KiB.
Publish once by atomic rename from a sibling temporary file without replacement.
Use the exact keys below. Reject duplicate keys, unknown keys, floats, booleans,
negative signs and missing values. IDs are 1 to 128 visible ASCII characters
without spaces. Files contain no paths.

1. The sender freezes the evaluated scene, drains pending updates and writes
   `prepare.json` with the applied boundary it expects Unity to confirm.
2. Unity checks session and applied sequence, verifies meshes, materials,
   lightmaps, camera and render readiness, binds the clocks, freezes and writes
   `ready.json`. Pending updates or partial application cannot confirm readiness.
3. The sender rechecks the binding and writes `capture.json`. Each engine
   captures under the freeze and publishes its own receipt, `sender.json` or
   `receiver.json`. Either save may finish first.
4. The sender checks both saves and writes `complete.json`. Unity rechecks and
   publishes `ack.json`. Remain frozen through acknowledgement. After tick 66
   keep the connection until the sender finishes.
5. On failure, timeout, disconnect, stale phase, unsupported time consumer or
   mutation, signal `sender.abort` or `receiver.abort` in the shot directory,
   thaw and discard the run. The pilot can cancel with `pilot.abort` in the run
   root. Check aborts while waiting and before accepting a phase.

## Common fields

All seven records repeat the entire binding verbatim in value. For example

```json
{"version":1,"capture_id":"0123456789abcdef0123456789abcdef","scene":"mansion","revision":"scene-1","session":"wire1","sequence":1,"camera":"12","tick":0,"rate_num":60,"rate_den":1,"time_us":0,"eye":"Mono","policy":"center1-ev0-v1"}
```

Use 32 fresh lowercase hex digits for `capture_id`. The evaluated scene
`revision` changes with the edit and is independent of the build commit.
Use actual wire `session` and stable evaluated `camera` IDs throughout.
The positive applied message count `sequence` advances and fits a signed
64-bit integer. Tick 66 has `time_us` 1100000 at the same 60/1 rate.
The other fields stay fixed.

## Additional fields on each save only

| Field | Required observation |
| --- | --- |
| state_before, state_after | Equal engine-local state fingerprint IDs covering the frozen interval |
| linear_sha256, display_sha256 | 64 lowercase hex digits each for the original linear and display artifacts |
| evaluated_tick, shader_time_us | Integers matching tick and time_us from actual evaluation and shader clocks |
| samples | Integer 1 |
| algorithm, seed | Sender `"path-center"` and integer 1, receiver `"urp-center"` and JSON null |
| exposure_ev, view | Integer 0 and `"Standard-sRGB"` |

Policy `center1-ev0-v1` requires a full 1920 by 1080 frame, centered primary
samples, linear Rec709, unity gain and Standard sRGB output. Disable dynamic
resolution, AA, multisampling, temporal history, denoise, depth of field and
post effects. Preserve independent native receipts for all applied controls.

## Validation boundary

Call `transaction.validate_run(root)` in Python or
`bl::transaction::validate_run(root)` in C++17 on a finished run. Both return
two shots in tick order keyed by phase stem and throw on invalid evidence.
For live native checks, call `valid(record, phase, prepare)` after `read(path)`.
Check prepare against itself first. The caller owns lifecycle and publication.

These checks establish structural consistency. The producer must enforce
causal order and immutability. The collector must independently verify hashes,
source identity, actual clocks, settings and probes. A valid pair cannot by
itself establish synchronization, Look compatibility or visual parity.
Preserve the raster null seed even when that prevents a Look v1 comparison.
