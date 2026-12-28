# 1104 independent acceptance fixtures

Test expectations from the spec and sample before implementation inspection.

* At depth 10 m with sensor width 36 mm and focal length 50 mm, a point 1.8 m right of the axis lands at 75% of the original width for both portrait and landscape. A point 0.9 m above the axis lands one eighth of the width above center. An asymmetric crop subtracts its origin without changing projection. A 7.2 m orthographic width gives the same result at any depth.
* Reject unknown profiles, negative or out-of-bounds crops, empty dimensions, overflow, malformed or nonfinite numeric inputs and unavailable hardware before render. Do not replace a prior PNG or its report after failure or cancellation. A subsequent valid request should complete.
* Require one report per completed PNG, with the request, applied pose and post, and missing evidence disclosed. Verify the selected camera, world, viewport and project settings remain unchanged. Run these checks in an isolated Unreal editor project via Hub, including cancellation during readback and during write and level switch or exit during capture.

Run py -3 tools/ll125/tests/1104/check.py -v for the CPU oracle, synthetic report checks and source guards. These checks do not execute UE.
Run the same script with commands for indexed console requests. Place a visible marker 10 m forward, 1.8 m right and 0.9 m above a selected camera with no additional lens distortion. For each eligible profile execute the corresponding command, run the script with verify INDEX PNG_PATH, then check the marker center against the printed position within one pixel. Repeat the orthographic case at 20 m. Record unavailable profiles separately.

For rejection change the crop height of case 2 to 1080, or substitute NaN for EV, and verify no output. Compare hashes of saved pairs before and after invalid requests and Blendity.CancelCapture. Re-run a valid case to verify a fresh pair with the previous hashes unchanged.
