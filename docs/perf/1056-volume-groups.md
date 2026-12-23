# Volume Group comparison

No measured result is recorded here. The Hub owns exclusive Windows runs.
Keep raw rows and the report with the matching revision, compiler, flags,
runtime DLL hashes, fixture hashes, machine, quiet slot and correctness logs.
Invalidate affected results after changes.

## Collection

1. On the joined revision run the full and lean native checks from 1053,
   including `--group vg124_1056`, the 1051 stress workload and the applicable
   1050, 1054 and 1055 receiver checks. Keep failures and unavailable runs
   visible. Run `py -3 -B tools/vg124/compare.py --self-test` without a timing slot.
2. Collect the 1010 baseline with its paired probes, pinned round 1006 scenes,
   Jolt and CPU renderer. Keep old-scene load, start, update, render, initial
   sync and working set separate for empty, no-group, active and dense cases.
3. Build tests/vg124/test_1056.cpp separately with BL_VG124_BENCHMARK defined
   only for that translation unit. Use the joined candidate release flags,
   core and editor objects (including regenerate and sender), Windows console subsystem
   a 12 MB stack and Psapi.lib. Exclude test and application mains. Use a DLL-free probe
   directory and the 1010 runtime. From the joined root in a reserved slot run

       py -3 -B tools/vg124/compare.py BASE/baseline.json --collect PROBE.exe RUNTIME NEW_DIR --probe-rev SHA

   This saves NEW_DIR/samples.json. Each invocation uses an isolated directory.
   The native probe constructs the same 16 by 16 grid of metre cubes on 2 m
   centers. Five warmup cycles precede 30 measured cycles. Each sample runs
   in a fresh process. Peak is process peak working set and retained is current
   working set after fixture teardown. These counters include process overhead.
   Use repeated-session stress results to investigate growth.

| Name | Elapsed microseconds | Counts |
| --- | --- | --- |
| index | Move all 256 indexed boxes up 2 m | Check old and new positions |
| occupancy | Reduce a second occupied step | Pending Stay events |
| burst | Reduce first simultaneous entries | Pending Enter events |
| generation | Preview one region from 256 prepared boxes | Apply checked outside interval |
| play | Mean Scene update at 60 Hz over 96 steps after 24 warmups | Final camera and listener event batch |
| reload | Decode saved volume registry | Verify identical reserialization |
| idle | Mean of 96 unchanged sender input checks | Verify profile and box edits invalidate the cache |
| transport | Encode and receive vg1 set in memory | Buffered lines and bytes including LF |

Queue length is the event batch before consumption or the encoded line batch.
Zero means no such batch in that operation. Transport excludes sockets and
engine work. Generation excludes mesh inference. Group-only cases have no
1.2.3 equivalent. Report their absolute distributions without estimating a
historical speedup.

## Receivers and aggregation

Generate lobby.stream with the 1050 receiver harness. For each installed
engine use the same collection command with its isolated console adapter,
engine runtime directory, fresh output path and the additional options
`--engine unity --stream PATH/lobby.stream`. Repeat for godot, unreal and
blender. Supply an adapter for the matching packaged build. It receives the
engine name as argv[1] and the complete stream as input.scene in its working
directory. Use a disposable project. Record adapter, engine and package
versions and retain traces. Return nonzero on failure or timeout (90 seconds).
Emit one stdout line beginning with `VG124 ` followed by a JSON object with

- elapsed_us for receiver application from first record through final commit,
  excluding startup and subsequent correctness checks
- peak_bytes and retained_bytes for the receiving process, queue_length for
  maximum pending records, sync_bytes for the full stream length, events for
  the number of emitted trace events
- correct set to true only after 1050 trace agreement or Blender metadata
  verification including owner membership and absence of gameplay actions.

Keep missing adapters marked unavailable. To import existing samples, use
schema 1, metadata with candidate_rev, warmups 5 and repeats 30, plus
stream_sha256 for receivers. Every row adds scene (workload name), build
(candidate), run (0 through 29) to the metrics above. Include base_rev and
complete base rows only for genuine paired measurements of the same work.

    py -3 -B tools/vg124/compare.py BASE/baseline.json --samples NATIVE/samples.json --samples UNITY/samples.json --samples GODOT/samples.json --samples UNREAL/samples.json --samples BLENDER/samples.json --correct

Use --correct only after independent correctness review on these exact builds.
Exit 1 denotes missing evidence or investigation, 2 invalid CLI/data, 0 ready
for review. Never claim performance on a blocked result. Inspect raw rows and
run IDs outside 1.5 times the inclusive interquartile range beyond each quartile.
Keep outliers in medians, nearest-rank p95 and candidate minus base paired
deltas. A p95 increase over 10% flags investigation (positive over zero also
flags, with undefined percentage). Repeat the entire matched run in a clean
slot, isolate repeatable costs by workload, fix via the owning task and rerun
correctness and measurements before sign-off.
