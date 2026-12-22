# 0968 performance evidence

Hub only. Use scratch project and trash. Archive commands, build SHA, fixture manifest, binary hashes, raw logs and quiet-window records with each JSON report.

Run both 0934 captures in a single timed-window script using identical settings. Compare full and reduced separately. After the window run

    py -3 -B tools/ac123/compare.py BASE_MANIFEST BASE_RAW NEW_MANIFEST NEW_RAW WINDOW_LOG > pair.json

This recomputes both summaries via bench.py. Exit 2 rejects invalid evidence. Exit 1 requires inspection of comparisons. Separate changed outputs and unresolved timers. For preview or physics p95 over +10%, repeat in a fresh clean window running candidate first, retaining reference first in the command. If repeated, inspect slow raw indices against working set, part counts and pooled physics step tails. Record case, both ratios, suspected cause, trace links, fix or unresolved reason and rerun before disposition. Check capture order and window membership against Hub logs manually. Edit deltas are informational. Physics is the 0934 Jolt control, not a measurement of new compound shapes.

## Candidate headless session

After generating and checking 0933 fixtures, outside timing run

    py -3 -B stress/ac123/session.py SCRATCH/meshes.json --prepare SCRATCH/doors.txt

Set BLENDITY_AC123_DOORS to the absolute doors.txt path for one exclusive scratch blendity_stress --only ac123 invocation. Capture stdout as UTF-8 and require success and a clean window. Outside timing run

    py -3 -B stress/ac123/session.py SCRATCH/stdout.log > session.json

After five warmup frames the runner alternates 640 and 660 mm door meshes on owner 37 of 100 for 1000 preview requests. Every hundred edits it first requests and immediately cancels a batch. Cancellation includes dispatch and the first frame. Ten settling frames precede each resident sample. Request includes dispatch and the first frame, wait measures each additional frame. Summaries give median, nearest-rank p95, maximum and counts over 16.7 ms as a diagnostic. No display presentation, GPU latency or proof of worker reclamation is implied. Check growth and checkpoints across repeated runs. A skipped section supplies no evidence.
