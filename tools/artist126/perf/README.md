# Live Link load and latency

Run from the repository root with Python 3.9 or later. The tool reads capture files and prints JSON to standard output.

```sh
python -B tools/artist126/perf/a126_perf_report.py --plan
python -B tools/artist126/metrics/a126_baseline_trace.py sender.jsonl receiver.jsonl
python -B tools/artist126/perf/a126_perf_report.py runs.json sender.jsonl receiver.jsonl
python -B tools/artist126/perf/a126_perf_report.py --require-live runs.json sender.jsonl receiver.jsonl
python -B -m unittest discover -s tests/artist126/perf
```

Run the baseline trace checker on the same JSONL files before qualifying a capture. The plan lists 1,040 cells. It crosses four profiles, two hardware tiers, cold and warm caches, five workloads, and 13 receiver and slowdown combinations. Each receiver runs solo and all four run together. Repeat each topology without throttling and with each of its receivers throttled individually. Reserve real captures with the Hub. Give each repetition a new run ID. Repeat from the same fixture and profile-independent settings for each profile.

## Capture a trial

1. Use the 002/089 patterned-room fixture and fixture verifier. Make a disposable scene copy with the plan's setup and workload edits. For the empty workload, use only a one-metre test cube. For room and upload workloads, add a one-metre test cube beside the entrance before capture. In the architectural grid, add it beside the first room's entrance. Keep clean-import references and source hashes. Pin the build and receiver package hashes, fixture revision, camera, renderer and settings. Start cold trials with fresh processes and caches. Prime warm trials in the same configuration, then restore the unchanged fixture before capture.
2. Use the same-host monotonic nanosecond clock and the 007 v1 trace contract. Stamp input once and copy the source timestamp, object alias, edit ID and revision to each destination's records. Stamp complex release once too. Use 023 edit and release events for their timing. Only a complex edit with a preview may advance its revision at release. A texture preview and its final payload share one revision under 024. Transfer the complex preview by release. Its apply and render may follow release if it renders strictly before final apply. Keep the original trace fields and uint64 ranges. JSONL files can be split between sender and receivers or combined. Trace only one final apply and independently verified displayed frame per expected edit. A new epoch supersedes the old one across every alias for that run and destination. Later observations from the old connection make the run partial. Preserve the opaque object alias across connection epochs, and keep a new edit ID for each logical operation. Record file size, CPU and GPU time, peak resident memory, and missed frames for the same capture interval. Agree on the frame budget and missed-frame counting method before collecting.
3. Exercise Simplified mode and negotiated texture preview support. Use a synthetic 4096 × 4096 RGBA payload with fixed lossless settings across all profiles. For a repeatable load texture, generate 4096 × 4096 pixels of RGB bytes with Python's `random.Random(126095).randbytes(4096 * 4096 * 3)` and set every alpha byte to 255. Encode the resulting RGBA raster as PNG and record its hash once. The final transmitted payload must be at least 8 MiB. Drive the edits while the full payload is in flight. For every edit, start between the sender's final transfer start and the receiver's final texture apply. Release the complex drag within that window too. The first correct final complex frame may arrive afterward. Retain transfer logs so review can confirm wire overlap. For the interrupted trial, cancel the first drag through 023's Cancel path. Read back the restored wall before beginning the replacement drag. Write this checkpoint to the manifest. Retain the native cancellation, Undo and reconnect logs when exercising those recovery paths in joined verification.
4. Inject at least 100 ms at the reception-to-apply boundary for previews and final payloads of the selected receiver and allow at most one measured apply per 100 ms there. The other receivers use their normal path. Log the injection and check the resulting cadence. Keep frame verification and final state checks independent of message acceptance.
5. After the last verified displayed frame of each object, read back the native object or asset. Compare a SHA-256 digest of normalized geometry, UVs, assignments, texture or relevant state against the independent clean-import reference. Record a canonical absence result for deletion. Compare one final object revision and digest per connected destination. Attach the raw frame and native comparison logs in the Hub's evidence record. The report checks the capture's declared provenance and supplied evidence.

For renderer and fallback variants, run the supported variant using the matrix's renderer instructions and identify it in `settings`. Use equivalent variants for cross-profile comparisons. Joined acceptance tracks supported, blocked and failed routes separately.

## Manifest v1

The top-level JSON object has `v: 1` and `runs`, an object keyed by the positive decimal run ID in the trace. For example, a synthetic one-receiver record for the empty workload looks like this.

```json
{
  "v": 1,
  "runs": {
    "1": {
      "profile": "balanced",
      "tier": "lower",
      "cache": "cold",
      "workload": "empty",
      "topology": "unity",
      "slow": null,
      "slow_interval_ms": 0,
      "evidence": "fixture",
      "device": "fixture PC",
      "fixture": "reference-block-v1",
      "workload_size": "1 object",
      "settings": "settings, receiver runtime and renderer identity",
      "profile_settings": "balanced defaults",
      "versions": {"blendity": "trial build ID", "unity": "receiver package fingerprint"},
      "edits": {"move": [42, 7]},
      "resources": {
        "sender": {"cpu_ns": 100, "gpu_ns": 50, "peak_memory_bytes": 2000, "file_bytes": 1000, "missed_frames": 0},
        "unity": {"cpu_ns": 200, "gpu_ns": 60, "peak_memory_bytes": 2500, "file_bytes": 1200, "missed_frames": 1}
      },
      "final": {
        "unity": [{
          "object": 42,
          "revision": 8,
          "ns": 30,
          "expected_digest": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
          "observed_digest": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
          "method": "fixture clean-import and native state readback"
        }]
      },
      "interruption": null
    }
  }
}
```

- Use `balanced`, `maximum`, `efficient` or `custom`. Put profile-specific knobs in `profile_settings` and shared settings or versioned references in `settings`. Use a stable hardware and deployment identifier in `device`. Use distinct hardware identifiers for the lower and higher tiers. Set `workload_size` to the string `67108864` for the two upload workloads and record the scene signature in `fixture`. Use a stable size label for the other workloads.
- Set `topology` to `all` or a lower-case receiver name. Set `slow` to the selected receiver or null. `slow_interval_ms` is 100 for a slow run and 0 otherwise. Each plan action maps to an expected `[object, edit]` pair. In `versions`, record the Blendity candidate and a stable package fingerprint for each connected receiver. Use that receiver fingerprint across all cells, including solo and simultaneous runs. Record engine versions, renderer variants and shared knobs in `settings`. Every resource count is a measured nonnegative integer. File sizes are the final generated local files for the capture.
- For `interrupted`, supply `interruption` with `object`, the cancelled `edit` ID, `input_ns`, `cancel_ns`, `expected_digest`, and `observed`. Key `observed` by each connected receiver and give its recovery checkpoint's `ns`, `digest` and verification `method`. The cancelled edit has no final stages in the 007 trace. Its replacement uses the same object and a different edit ID.
- Mark synthetic checker inputs `fixture`, incomplete capture sessions `partial` and real independent native evidence `live`. Incomplete action or final evidence downgrades the result to partial and returns 1. Malformed records, duplicate events and unreadable inputs return 2. `--require-live` returns 0 only with a complete matched matrix from one candidate and exclusively verified live runs.

## Read the report

Each destination reports first correct display latency, available preview latency, final texture latency, and final complex latency from release. Rows contain median, nearest-rank p95, worst and miss count in the proposed budgets. The accepted transform upper bound is 33 ms. The proposed “under” budgets for the other targeted rows are strict. Resource totals and independently checked final revision evidence appear per run. Sender resources appear separately. Preview and final trace payload bytes are counted once per destination.

Cross-profile groups match the hardware tier, cache, workload, receiver topology, slowdown, device, versions, fixture, size and shared settings. Repetitions pool latency samples within the same profile settings and destination. The report lists unmatched or missing live cells and retains fixture and partial runs separately from qualification. The `qualification_issues` field lists cross-cell identity conflicts that prevent completion even when all cells have matched live runs. Proposed latency misses remain visible as measurements. Live acceptance needs native capture review and the broader joined checks.
