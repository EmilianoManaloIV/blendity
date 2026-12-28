# 1442 Volume probe tick publication

- **Status** approved by Hub for #555, base 7249788c8. In review.
- **Scope** disposable volume probes and focused CPU checks only. Trial 6692 lost Unreal controls tick 4 when tick.txt disappeared between the existence check and read. Preserve existing schedules and sealed evidence.

## Acceptance

1. Write and close a complete sibling temporary marker before replacing the destination atomically. Never unlink the previous marker. Bound retries for transient Windows sharing failures and fail the sender on persistent write or replacement errors.
2. Unreal polls once per attempt. Missing or transiently locked files defer to another frame within the existing deadline. Repeats and older markers never advance. Reject malformed and skipped ticks. Preserve barriers and reconnect order. Audit Blender, Godot and Unity polling.
3. Exercise concurrent publication and polling, deterministic error paths and strict tick progression with isolated CPU checks and independent review. Hub retains the fresh matched build, controls through reconnect and four-engine campaign. No credits from an incomplete run.

## Evidence and limits

- Windows CPU tests in tests/test_volume_ticks1442.py cover the extracted sender helper, 99 successive replacements with acknowledgements, real read and replacement locks, retry exhaustion, failed temporary output and malformed, stale and skipped input. Clang C++17 syntax checked the full sender with a scratch revision header. Unreal 1383, Blender 1385, volume scope 1349 and journal integration tests passed except the permission-dependent symlink test.
- Unity VGProbe.Read catches IOExceptions and waits for its expected tick. Blender baseline read and supplemental number already tolerate absence. Godot glive.read yields zero for missing files and godot_volume waits for the requested tick. Blender and Godot baseline advance on larger numbers and rely on the sender barrier. No other reader changes. This check covers cooperating probes in fresh case directories, not arbitrary marker injection.
- Windows CRT file opens can report only EACCES for a sharing conflict. Persistent denial in that form reaches the existing timeout without advancing the tick. Retain the existing sender barriers, session tokens and native receipts. No fresh editor, platform parity or gameplay claims.
