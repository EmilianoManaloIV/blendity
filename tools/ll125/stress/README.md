# World stress checks

Run from this directory. Python checks exercise recorded observations only.

    py -3 -B test_world.py -v
    py -3 -B ../metrics/measure.py --synthetic -- py -3 -B world.py slow 4 bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb py -3 -B synthetic.py

In a Hub build slot compile the standalone scheduler probe from the joined root
with a C++17 compiler, e.g. on Linux in a fresh scratch allocation

    c++ -std=c++17 -O2 -Isrc tools/ll125/stress/world.cpp src/editor/ll125/ll125_streaming.cpp -o "$SCRATCH/world"
    "$SCRATCH/world"

It checks logical residency and transactions only. Cells 1 through 10000 form
a line, each with a unique sensor and a reference to prop 1+(cell-1)%1000.
All props depend on one mesh and one offscreen shadow object. Full residency
means 11002 references. Each cycle starts empty. For i=0..99 focus on 100*i+2,
step right, teleport to 10000, unload. Include immediate neighbors and retain
resident second neighbors. The peak is four cells. Replay after reconnect.

## Live driver contract

Reserve an isolated Hub slot and use the 1128 runner with an external driver.
For each case full, scoped, duplicate, slow and churn use both 1 and 4 clients.
Example in PowerShell with a joined checkout and driver supplied by the operator

    py -3 -B ../metrics/measure.py --hub-slot $slot -- py -3 -B world.py scoped 4 $sha py -3 -B $driver

Keep each JSON report separately. Require exit zero and inspect the raw rows,
per-peer deltas, p95, peaks and regressions. Compare full and scoped reports
only with otherwise identical controls. Never claim gains within run noise.
Keep 1130 live verification and raw receiver traces alongside the reports.

- Read 1128 side and pair plus case and clients from stdin. Reset isolated
  1126 Outdoor copies, using the line fixture above as an overlay. Hash the
  staged input with SHA-256. Pin the sender and matching plugins to BASE in
  world.py or the supplied joined commit. Use Unity alone or add Unreal,
  Godot and Blender, in that order. Keep Blender metadata-only.
- Measure the same edit after settling. For full and scoped move the first
  prop. For duplicate create 999 copies from one mesh before measuring an
  individual material change. Inspect all 1000 identities in a full preflight.
  For slow pause the last receiver across an edit, observe other peers apply,
  then resume. For churn measure the crossing. Interrupt a transfer, cancel,
  reconnect and compare the installed scene against the expected snapshot
  including local overrides. Never write into the original gallery.
- Run the 100 cycles above in each capture. Legacy and full runs keep all
  10000 regions through each traversal then clear the managed scene. Other
  candidate cases use cells. Sample loaded_regions at cycle peak. Count holes,
  orphan props and duplicate events throughout. After each unload wait for
  acknowledgments under a fixed driver deadline, then sample pending items
  and queued bytes from the sender per session (1087), stale actors and
  triggers from receiver inventory, and retained resource counts and bytes
  from allocation tracking. Compare with clean idle counts after warm-up.
  Fail on timeout or unavailable observations. Preserve logs on failure.
- Emit 1128 custom data plus the fields in synthetic.py. Use lowercase app
  IDs and Blendity for the editor. Record per-app negotiated ceilings in
  context.limits on both sides. Candidate budgets include the 50 ms editor
  frame ceiling. The wrapper validates observations and forwards them to
  measure.py for paired analysis. It cannot authenticate a driver or infer
  live results from synthetic data.
