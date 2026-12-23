# Measuring Live Link

From this directory, run the deterministic fixture with Python 3.

    py -B measure.py --synthetic -- py -B example.py

For actual measurements reserve both Windows slots, WSL and the GPU with the Hub.
Replace --synthetic with --hub-slot SLOT_ID and supply the real driver after --.
The slot ID is an attestation. A non-listening IPv4 loopback bind on port 49128
excludes other invocations in this network namespace across checkouts. It cannot
exclude unrelated jobs, other namespaces or orphaned editors. Check those before
starting and after interruptions. Use isolated project copies. The driver must
stop its jobs before returning and fail on missing telemetry or timeout.

## Driver protocol v1

The runner launches one process per side per pair. Read a UTF-8 JSON object
from stdin with side (baseline or candidate) and pair (zero for discarded
warm-up, then 1 through --pairs, default and minimum five). Order alternates.
Reset to identical state each time, including after warm-up. Emit one JSON
object to stdout as in example.py. Send logs to stderr.

- revision identifies the complete sender and plugin build set, stable per side.
  Pin the prior 1.2.4 build and joined candidate separately.
- context must match across all calls. Include hardware, scene, cache (cold or
  warm in separate reports), path (script ID), input (fixture digest), scenario,
  and any other controls such as camera, scene revision, quality and interval.
- apps maps unique peer or sender IDs to observations. Keep profile (renderer
  and version), application set and stream names fixed. Include Blendity for
  editor frame checks. For heterogeneous negotiated limits run separate
  heavy reports for each limit set against the same workload.
- capture.py is optional. Mark input_ns at authoring and visible_ns at first
  verified presentation of that edit, using one monotonic ns clock. For idle
  use a no-op marker and next unchanged presentation. For cancellation use
  cancel input and visible confirmation. Never substitute queue acceptance.
- Collect every frames_ms interval including stalls. Sample peak process
  resident cpu_bytes, attributed gpu_bytes and queue_depth (items) through
  the whole observation, keeping the same profiler and cadence. Record method
  in context. cpu_pct uses process CPU time divided by elapsed time (one
  core is 100%). Report actual captures count and cumulative bake_ms.
- Count wire bytes once per stream per peer including retransmissions.
  Always supply geometry, image and lightmap. Add all other streams including
  bindings and transform when used, with explicit zeros on the other side.
  List pages by ID once per transmitted page including repeats. Use zero
  only for observed absence. Missing measurements invalidate the comparison.

## Proposed gates

Scenario | Candidate checks
---|---
idle | Zero captures and bake time, median CPU at most 105% of baseline
transform | No geometry, image or lightmap payload
room_transform | Transform rules plus p95 visible latency at most 100 ms
reuse | No lightmap payload
dirty | Exactly context.dirty_page and only optional bindings in addition
heavy | context.limits contains queue_depth, queue_bytes, cpu_bytes and gpu_bytes ceilings. Require true picture_preserved and cancel_ok on each app and all frames at most 50 ms
custom | Descriptive only. World lifecycle assertions belong to 1135

Save stdout as JSON. Exit 2 means unusable evidence, 1 means a proposed
budget violation and 0 means no listed violation. Raw includes warm-ups.
Each app reports per-repeat statistics, pooled frame distribution, maximum
frame, stalls over 50 ms, and candidate minus baseline differences.
Median and nearest-rank p95 use measured samples only. Higher costs indicate
possible regressions. Treat changes within noise as inconclusive and repeat
before claiming gains. Neither synthetic data nor passing a subset of gates
qualifies a release. Validate edit correctness separately.

For 1072, use DeltaTransform to select the workload. Measure actual writer
bytes instead of inferring them from invalidation flags. For 1074 pass
TransferQueue.depth() and .bytes() to Capture.peak after each queue change.
The latter is peak staged queue_bytes, required for heavy runs. It is distinct
from cumulative wire traffic and process memory.
Fixture drivers must set synthetic to true at the top level to reject accidental use with --hub-slot.
