"""Independent world acceptance cases using synthetic observations only."""
import unittest

import synthetic
import world


HEAD = "c" * 40


def observation(case="churn", clients=4, side="candidate"):
    request = dict(side=side, case=case, clients=clients, pair=1)
    return synthetic.sample(request, HEAD), request, HEAD


class WorldAcceptance(unittest.TestCase):
    def test_all_cases_single_and_four_peer_legacy_and_current(self):
        for case in ("full", "scoped", "duplicate", "slow", "churn"):
            for clients in (1, 4):
                for side in ("baseline", "candidate"):
                    with self.subTest(case=case, clients=clients, side=side):
                        args = observation(case, clients, side)
                        self.assertIs(args[0]["synthetic"], True)
                        if side == "baseline":
                            self.assertEqual(args[0]["revision"],
                                             "439a18a37aaf1b1869e652c4be4fb89f9c56d363")
                        world.validate(*args)

    def test_each_peer_must_drain_and_remove_stale_state(self):
        for field in ("pending", "queue_bytes", "stale_actors", "stale_triggers",
                      "duplicate_events", "holes", "orphan_props", "resources",
                      "retained_bytes", "loaded_regions", "cycle"):
            with self.subTest(field=field):
                args = observation()
                peer = args[0]["apps"]["godot"]
                peer["unloads"][-1][field] = peer["clean"].get(field, 0) + 1
                with self.assertRaises(ValueError):
                    world.validate(*args)

    def test_growth_inside_clean_budget(self):
        for field in ("retained_bytes", "resources"):
            with self.subTest(field=field):
                args = observation()
                peer = args[0]["apps"]["blender"]
                peer["clean"][field] = 200
                for i, row in enumerate(peer["unloads"]):
                    row[field] = i
                with self.assertRaises(ValueError):
                    world.validate(*args)

    def test_missing_cycle_replay_and_missing_peer(self):
        args = observation()
        apps = args[0]["apps"]
        rows = apps["unreal"]["unloads"]
        last = rows.pop()
        with self.assertRaises(ValueError):
            world.validate(*args)
        rows.append(rows[-1])
        with self.assertRaises(ValueError):
            world.validate(*args)
        rows[-1] = last
        world.validate(*args)
        del apps["unity"]
        with self.assertRaises(ValueError):
            world.validate(*args)

    def test_peer_failure_requires_recovery(self):
        for case, peer, field, value in (
            ("slow", "unity", "advanced_during_pause", False),
            ("slow", "blender", "paused", False),
            ("scoped", "unity", "mode", "full"),
            ("scoped", "unity", "reconnected", False),
            ("scoped", "unreal", "overrides_preserved", False),
            ("duplicate", "godot", "mesh_resources", 2),
            ("duplicate", "godot", "distinct_props", 999),
            ("full", "Blendity", "cancel_ok", False),
            ("full", "Blendity", "picture_preserved", False),
            ("churn", "blender", "state_matches", False),
        ):
            with self.subTest(field=field):
                args = observation(case)
                app = args[0]["apps"][peer]
                original = app[field]
                app[field] = value
                with self.assertRaises(ValueError):
                    world.validate(*args)
                app[field] = original
                world.validate(*args)

    def test_heavy_frame_and_negotiated_limits(self):
        args = observation()
        apps = args[0]["apps"]
        apps["Blendity"]["frames_ms"] = [12, 50.01, 10]
        with self.assertRaises(ValueError):
            world.validate(*args)
        apps["Blendity"]["frames_ms"][1] = 50
        for key in ("queue_depth", "queue_bytes", "cpu_bytes", "gpu_bytes"):
            with self.subTest(key=key):
                limit = args[0]["context"]["limits"]["unity"][key]
                apps["unity"][key] = limit + 1
                with self.assertRaises(ValueError):
                    world.validate(*args)
                apps["unity"][key] = limit
                world.validate(*args)

    def test_wrong_revision_or_workload(self):
        for side in ("baseline", "candidate"):
            args = observation(side=side)
            args[0]["revision"] = "d" * 40
            with self.assertRaises(ValueError):
                world.validate(*args)
        for key, value in (("regions", 9999), ("props", 999), ("scene", "mixed"),
                           ("path", "slow"), ("input", "")):
            with self.subTest(key=key):
                args = observation()
                args[0]["context"][key] = value
                with self.assertRaises(ValueError):
                    world.validate(*args)


if __name__ == "__main__":
    unittest.main()
