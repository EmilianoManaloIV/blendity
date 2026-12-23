# Recheck the 1.2.4 Live Link baseline

From the repository root, use the retained e5edc13d-b run directory and
the directory containing the three original scenes in tests/fixtures/vg124/manifest.json.

~~~powershell
py -3 -B tools/ll125/baseline/capture.py $run $originals
py -3 -B tools/ll125/baseline/test_capture.py $run $originals
~~~

Save stdout as JSON. Exit zero covers the archived observations and any
explicitly supplied timing record only. Inspect historical.complete and
timings.status separately. Never score candidate changes from this alone.
The tool ignores report.json and reruns the [prior checks](../../vg124/live/README.md).
It pins the manifest and all 20 receiver exports byte for byte. Mixed
uses the Mansion fixture with six scripted states. Only Mixed checks shared
ticks directly. Other connection overlap relies on the archived operator
record and per-scene sender.log. Blender covers metadata. The archived
sender binary digest identifies the probe sender, not the installed editor.
Reference 439a18a3 includes Unity metadata corrections after e5edc13d.

The receiver modes in context.json describe the historical run. See each
scene's unity-editor.log, unreal.log, godot-live.log and blender-live.log
and the operator's gb-hub.md. No calibrated images were captured by this
check. The prior issues come from gb-hub.md, unity-hub.md and the job logs
named in context.json. The Linux failure occurred on a PR merge revision.
An abandoned job supplies no assertion result.

## Optional isolated measurements

Reserve a Hub timing window with both Windows slots and WSL idle. Use
disposable projects. Retain the driver logs. Supply one UTF-8 JSON object
per host, receiver, case, renderer, path and cache state with
`--timings FILE`. See Baseline.record in test_capture.py for a synthetic
example. Copy reference, binary and the case sha256 from the verified
report after checking them against the run. Set host, hardware, engine
(lowercase), engine_version, renderer, settings (record camera, exposure,
quality, resolution, seed and output transform), script and slot. Attest
isolated and warmed_up as true only after a separate warm-up. Reset cache
before each cold measurement. Keep warm measurements in a separate file.

Use at least five paired repeats in run order. For each repeat record
maximum frame_ms, input-to-display visible_ms, bake_ms, peak cpu_bytes,
gpu_bytes and queue_depth and totals per stream in stream_bytes. Each
metric and each named stream is an array. Omit the timing file if a
required metric is unavailable. Never substitute zeros for missing data.
The tool retains raw observations and computes median, nearest-rank p95
and maximum across repeats. It trusts operator provenance and preserves
extra fields. Use the performance harness for matched candidate comparisons.
