# Frozen Mansion diagnostic

Run from a clean joined checkout with Python 3. Use a trusted local scratch parent outside the repository, short and without spaces. Keep each generated directory private. The pilot creates a new project per attempt and never resumes an earlier run. The gallery argument points to the verified 1126 directory containing mansion.json and mansion.scene.

## CPU only

    py -3 -B tools/ll125/visual/pilot/test_pilot.py
    py -3 -B tools/ll125/visual/pilot/pilot.py $gallery $scratch

Staging prints a new directory. Check pilot.json, the scene with camera 12 and GalleryLamp, the embedded package in unity/Packages, and empty run/0 and run/66. No editor starts. The 1125 shader, Card and calibration samples follow the 1132 URP diagnostic. One camera pose serves both ticks.

## Live run for the Hub

Require a reserved idle editor/GPU window, joined 1365–1371, a clean matching Windows full build with revision.txt at its root, its independently approved executable digest, licensed Unity 6000.6.7f1 and cached URP 17.6.0 dependencies. Use an isolated editor account with no manual port and no other Live Link session. Set the absolute paths, digest and actual UTC slot end in Unix seconds. Launch only after the Hub grants the window.

    $env:MANSION_SLOT = git rev-parse HEAD
    py -3 -B tools/ll125/visual/pilot/pilot.py $gallery $scratch --live --unity $unityExe --build $buildRoot --sha256 $approvedDigest --until $endEpoch
    Remove-Item Env:MANSION_SLOT

The slot must have over 90 seconds and at most one hour left. The supervisor reserves 30 seconds for cleanup and stops waiting after ten minutes. The environment variable guards against accidental launch. It does not reserve resources.

1. Unity holds automatic discovery in this disposable session, renders the card and opens an empty saved scene. The pilot checks hashes, camera, UV2 orientation, swatches, other 1125 probes and sRGB transfer before starting Blendity.
2. Blendity bakes once in manual mode. Only its PID-bound discovery port reaches the real Unity client. The sender owns the freeze, one-sample CPU Path, west wall move of −0.25 m on owner 10 and camera rename. The receiver owns the applied scene and URP capture. Require one session, fresh IDs, exact sequences and a retained bake on 11. Inspect applied evidence for one direct lamp, stale 10 and unchanged 11.
3. Unity waits after the second ACK until the sender exits. Inspect unity.log, batch.log, run/reference.log, native transaction files and original images. A successful control audit writes diagnostic.json with blocked status. Missing material, landmark, calibration and human evidence still block qualification. Never infer a lock from completion.

To interrupt, create an empty run/pilot.abort. On errors keep all logs, discard the pair, confirm both editors and helpers are idle and start a fresh attempt only within a grant. Check a repeat and an interrupted run followed by reconnect in a new project. Never substitute an archived stream or reuse a failed directory.
