# Analytic calibration targets

Run from the checkout with Python 3.

    py -3 -B tools/ll125/calibration/calibrate.py
    py -3 -B tools/ll125/calibration/calibrate.py --defect flip_uv
    py -3 -B tools/ll125/calibration/calibrate.py --observed probes.json
    py -3 -B -m unittest discover -s tools/ll125/calibration

Use scene() from calibrate.py for a fresh copy of the isolated targets in
tests/fixtures/ll125/calibration/scene.json. A receiver adapter can also request
scene("flip_uv"), scene("double_sun"), scene("wrong_space") or scene("off_axis")
to invert V, duplicate direct energy, interpret encoded samples as linear or
translate the camera 10 cm right. Discard the copy and call scene() to restore.
The CLI prints the observed arrays and failed keys. Supply only the flat arrays
object to --observed. Zero means agreement within 0.000001 absolute per scalar,
one means mismatch and two means invalid invocation or unreadable data.

## Reference derivation

Each target is a separate experiment in metres, +X right, +Y up, +Z forward.
Use linear RGB before exposure or display processing, no jitter or filtering.
expected.json contains fixed analytic values, never captured output.

- At 90 degrees vertical field of view the focal length is 540 pixels.
  Add (540 x/z, -540 y/z) to the frame centre in top-left edge coordinates.
  The second marker moves 270 right and 135 up from centre.
- A normal-facing Lambertian card returns half of pi divided by pi under
  direct light alone. The separate point source gives 16 divided by squared
  distance in lux at normal incidence.
- Sample the quad at x = -1,+1 for each y = -1,+1 in that order. The second
  texture coordinate set maps the full nearest-sampled page, row zero at V=0.
  Each scalar is a distinct linear texel ID. Bind primary_uv to TEXCOORD_0
  and corners to TEXCOORD_1. A primary-channel fallback swaps columns.
- Decode each RGB patch with the inverse sRGB transfer function (divide by
  12.92 below 0.04045, otherwise raise (c+0.055)/1.055 to 2.4). Read metallic
  directly and square perceptual roughness for the microfacet parameter.
- A 45 degree ideal mirror redirects +Z into +X toward the red hemisphere.
  Record the unit ray and its RGB separately. The opposite hemisphere is blue.
- Composite straight red over opaque blue. Each RGB triple is (a,0,1-a).

The numeric tolerance covers rounding of these controls only. Real captures,
repeatability, renderer-specific material behavior and visual gates require
separate measurements. A synthetic pass cannot qualify a receiver.
