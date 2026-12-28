# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the sampling projection only. Synthetic data cannot establish a Look lock."""
from copy import deepcopy
import json
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/ll125/visual"))
import look_proof
import test_frozen
from transaction.test_transaction import shot
import visual


def frame(tick):
    transaction = shot(tick)
    for receipt in transaction.values():
        receipt["camera"] = "12"
    nonce = transaction["sender"]["capture_id"]
    path = dict(device="CPU", engine="Path", backend="Embree", width=1920, height=1080,
                samples=1, target=1, max_bounces=4, clamp_indirect=10, guiding_updates=0,
                aperture_radius_m=0, focus_distance_m=10, denoise="off", algorithm="path-center",
                seed=1, seed_rule="pcg_hash(pixel*9781+sample*6271+1)", jitter="center")
    source = dict(profile="Blendity", sampling=path, exposure_ev=0, animation_frame=tick,
                  play_time_s=tick/60, filtered=False, filters=[], camera=dict(id="12"),
                  run=nonce, view="Standard")
    camera = dict(profile="UnityUrp", camera=f"Gallery_mansion_{tick}_Mono", quality="Ultra",
                  projection={"e00": .975})
    raster = dict(camera=camera, frame=311, renderedFrame=311, timeSeconds=4.6, msaa=1,
                  postProcessing=False, hdr=True, antialiasing="None", passFormat="R32G32B32A32_SFloat",
                  volumeStack="None", renderScale=1.0, volumePostExposure=0.0,
                  nonJitteredProjection=camera["projection"].copy())
    unity = dict(capture_id=nonce, linear=raster, controls=test_frozen.controls())
    return dict(transaction=transaction, sampler=visual.sampler_evidence(transaction),
                source=source, unity=unity)


class NativeLookControls(unittest.TestCase):
    def test_both_ticks_keep_renderer_specific_seeds_without_claiming_review(self):
        for tick in (0, 66):
            original = frame(tick)
            before = deepcopy(original)
            source, destination = look_proof.controls(original)
            self.assertEqual(original, before)
            self.assertEqual(look_proof.controls(json.loads(json.dumps(original))), (source, destination))
            for encoded, side, profile in ((source, "reference", "Blendity"),
                                           (destination, "destination", "UnityUrp")):
                data = json.loads(encoded)
                self.assertEqual(encoded, json.dumps(data, sort_keys=True, separators=(",", ":")))
                self.assertEqual(data["profile"], profile)
                self.assertEqual(data["sampler"], before["sampler"][side])
                self.assertNotIn("locked", data)
                self.assertNotIn("review", data)
            self.assertIs(type(json.loads(source)["sampler"]["seed"]), int)
            self.assertIsNone(json.loads(destination)["sampler"]["seed"])

    def reject(self, branch, **changes):
        for field, value in changes.items():
            original = frame(66)
            target = original
            for part in branch.split("."):
                target = target[part]
            self.assertIn(field, target)
            target[field] = value
            with self.subTest(branch=branch, field=field, value=value), self.assertRaises(ValueError):
                look_proof.controls(original)

    def test_missing_or_invented_seed_cannot_be_recovered_from_the_other_receipt(self):
        self.reject("transaction.sender", seed=None, samples=True, algorithm="urp-center")
        self.reject("transaction.receiver", seed=1, samples=1.0, algorithm="path-center")
        self.reject("sampler.destination", seed_state="unknown", seed=0)
        self.reject("sampler.reference", seed=True)
        for role in ("sender", "receiver"):
            incomplete = frame(0)
            del incomplete["transaction"][role]["seed"]
            with self.subTest(role=role), self.assertRaises(ValueError):
                look_proof.controls(incomplete)

    def test_integrator_drift_cannot_hide_behind_a_matching_path_receipt(self):
        self.reject("source.sampling", device="GPU", backend="unknown", algorithm="pcg-xy",
                    samples=True, target=2, seed=True, seed_rule="other", jitter="off",
                    max_bounces=5, clamp_indirect=0, guiding_updates=1, aperture_radius_m=.01,
                    focus_distance_m=9, denoise="on")
        self.reject("source", profile="UnityUrp", filters=["bloom"], filtered=True,
                    exposure_ev=1, view="Filmic")

    def test_disabled_post_effects_do_not_hide_changed_raster_settings(self):
        self.reject("unity.linear", msaa=True, renderScale=.5, postProcessing=True, hdr=False,
                    antialiasing="TAA", volumePostExposure=1, volumeStack="active",
                    passFormat="R8G8B8A8_SRGB", nonJitteredProjection={"e00": .976})
        self.reject("unity.linear.camera", profile="Blendity", quality="Low")
        self.reject("unity.controls", gain=True, exposure_ev=1, order="sRGB,gain")

    def test_stale_camera_clock_and_capture_ids_do_not_reuse_the_other_shot(self):
        for role in ("sender", "receiver"):
            self.reject("transaction." + role, tick=0, evaluated_tick=0, shader_time_us=0,
                        time_us=0, camera="13", exposure_ev=1, view="Filmic", capture_id="a"*32)
        self.reject("source", run="a"*32, animation_frame=0, play_time_s=0)
        self.reject("source.camera", id="13")
        self.reject("unity", capture_id="a"*32)
        self.reject("unity.linear.camera", camera="Gallery_mansion_0_Mono")


if __name__ == "__main__":
    unittest.main()
