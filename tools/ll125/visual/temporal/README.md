# Temporal consumption in a disposable Mansion pilot

The ordinary static Mansion receipts only report a job clock and a shader global.
This diagnostic adds two separate swatches per shot. It never inserts calibration
pixels into the scene, changes the original scene materials, or exports a locked
pair. It cannot establish that arbitrary scene shaders, Unity's built-in _Time
or gameplay consumed the capture clock.

## Hub procedure

Use a clean joined worktree, a fresh local build copy of the same revision and
a fresh disposable pilot directory. Keep the compiler outputs, overlaid source,
scene metrics and clock reports separate. Never install the diagnostic binary
or copy the instrumented bridge into another project. Commands below use
PowerShell from the clean worktree. All paths should be absolute.

1. Run CPU checks and emit a new source overlay in trusted scratch.

       $time = 'tools/ll125/visual/temporal'
       $rev = git rev-parse HEAD
       py -B -m unittest discover -s $time
       py -B "$time/clock_stage.py" --overlay $overlay

2. Under a Hub compile slot, apply only the emitted files at matching paths
   inside the disposable source copy. Build the Windows Full app with Embree
   and OpenEXR. Record the base revision, each overlaid file digest and the
   resulting executable digest independently. Use the pilot build layout with
   revision.txt identifying the base and dist/windows/Blendity.exe containing
   this instrumented build. Never attest this as an unmodified build. Check
   the overlay digests against timing.json from a CPU stage before going live.

       py -B "$time/clock_stage.py" $gallery $scratch

3. In an exclusive Hub slot only, after coordinating release and idle, supply
   the independently pinned executable SHA-256 and Unix deadline. The wrapper
   retains all 1371 live checks. It instruments the fresh embedded bridge and
   stages the shader under Assets before launching either process. As in 1371,
   use the local approved Unity 6000.6.7f1 environment and cached dependencies.
   Keep the printed pilot directory as $root. Use a new pilot for every attempt.

       $env:MANSION_SLOT = $rev
       py -B "$time/clock_stage.py" $gallery $scratch --live --unity $unityExe --build $build --sha256 $editorSha --until $deadline

4. After completion replay against the same clean worktree and independently
   pinned hashes. Review the native helper separately per ../frozen.md.
   Keep clock output outside the run. Never add its pixels to material,
   landmark or main scene measurements.

       py -B "$time/replay.py" $root $gallery --revision $rev --editor $editorSha --unity $unitySha

   Nonzero exit means no usable clock evidence. Successful replay returns a
   blocked diagnostic with the 1397 challenge, timing source hashes and four
   swatch hashes. The challenge covers the original pilot. Preserve the full
   separate clock report as well. Inspect post-run image hashes against an
   ordinary same-pin control, repeat, interrupt and reconnect in fresh scratch.
   Older pilots lack the swatches and cannot be upgraded by adding metadata.

## Clock-only experiment

After the camera job has joined and copied its result, an instrumented Path
tracer sends a fixed ray from that camera through the same Embree scene. At a
surface hit the thread-local probe shades an unlit emitter through the Path
integrator. It resets the seed per lane, reads the actual job time and never
writes the frame accumulation. Missing hits fail. Unity draws an 8 by 1 float
strip immediately after the URP capture, before leaving the frozen transaction.
The first draw uses the existing _BlendityCaptureSeconds global. The shader
reads it directly. Later draws change only that global. A finally block
restores the clock, active target and sRGB state even on failure.

Each role writes run/{0,66}/{sender,receiver}-clock.bin exclusively. The ASCII
header is T1409/1, role and capture ID separated by single spaces and terminated
by LF. Four little-endian float32 rows contain the clock followed by eight RGB
triples. Test the actual time, the opposite tick, 0.375 seconds and the restored
time. Neither scene geometry nor the evaluated timeline advances between rows.
For lane i red is 0.125 + time / 2 + i / 64 and green is its complement.
Blue encodes successive four-digit hex groups of the capture ID divided by
65536, with the receiver complementing the 16 bits before division. Require
both renderers to agree within 0.000002 on red and green and exact restoration.
Reject clock-only receipts with unchanged RGB, wrong ordering or relabelled
buffers. These checks assume trusted local execution and preserved originals.
They do not authenticate a hostile producer.
