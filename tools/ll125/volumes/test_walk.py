# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline Northlight trace regression and native probe source contracts."""
from math import dist
from pathlib import Path
import re
import unittest


PROBES = Path(__file__).parent / "probes"
UNITY = (PROBES / "VGProbe.cs").read_text(encoding="utf8")
GODOT = (PROBES / "glive.gd").read_text(encoding="utf8")


class StairController(unittest.TestCase):
    def test_signed_landing_and_contact_distances(self):
        # physical786 first and last horizontal positions on stair one.
        for source, x, first, last, skin in (
            (UNITY, 26, (26.5, -9.5), (26, -9), .02),
            (GODOT, -26, (-26, -9.5), (-26, -9.019892), 0),
        ):
            landing = (x, -9.5)
            suffix = "f" if x > 0 else ""
            self.assertIn(f"Vector3({x},0,-9.5{suffix})", source)
            self.assertIn(f"Vector3({x},.905{suffix},-9.5{suffix})", source)
            self.assertAlmostEqual(dist(last, landing), .30 + .18 + skin, delta=.0002)
            self.assertGreater(dist(last, landing), .045)
            if first != landing:
                self.assertGreater(dist(first, landing), .045)
            else:
                self.assertGreater(1.773346, .27)  # Godot recovered vertically.

    def test_only_verified_single_capsule_on_first_stair(self):
        for source, call, guards in (
            (UNITY, "Physics.IgnoreCollision(motor,walker)", (
                'TryGetValue(305', 'owner.name!="Walker"', 'solids.Length!=1',
                'part.ColliderId!="single"', 'part.GeneratedCollider!=c', 'c.isTrigger',
                'c.radius,.3f', 'c.height,1.8f', 'c.transform.lossyScale!=Vector3.one')),
            (GODOT, "body.add_collision_exception_with(walker)", (
                'a.objects.get(305)', 'walker.name!="Walker"', 'solid.get_child_count()!=1',
                'if candidate or not solid.get_meta("blendity_generated",false)',
                'solid.get_shape_owners().size()!=1', 'shape_owner_get_shape_count',
                'shape.disabled', 'shape.shape.radius,.3', 'shape.shape.height,1.8',
                'shape.global_basis.is_equal_approx(Basis.IDENTITY)')),
        ):
            for guard in guards:
                self.assertIn(guard, source)
            self.assertEqual(source.count(call), 1)
            self.assertRegex(source, r"if\s*\(?i==0[):{\s]+if\s*\(?walker[):\s]+" + re.escape(call))
            self.assertIn("Walker 305 pair ignored", source)

    def test_native_walks_retain_direction_budget_and_evidence(self):
        for source, tokens in (
            (UNITY, ("i<paths.Length", "sign in new[]{1,-1}", "Array.Reverse(way)",
                     "t<420", "trace.WriteLine", "Physics.GetIgnoreCollision(motor,walker)",
                     "Mathf.Abs(pos.y-target.y)<.27f", "unity-walks.json")),
            (GODOT, ("i in courses.size()", 'direction in ["up","down"]', "path.reverse()",
                     "frame in 420", "samples.append", "body.get_collision_exceptions().has(walker)",
                     "abs(target.y-body.position.y)<.27", "godot-walks.json")),
        ):
            for token in tokens:
                self.assertIn(token, source)

    def test_displacement_cannot_count_as_arrival(self):
        for source, movement, after, grounded in (
            (UNITY, "motor.Move(", "var remaining=target-pos", "motor.isGrounded"),
            (GODOT, "var floor_hit=body.move_and_collide", "var remaining=target-body.position",
             "if not floor_hit:break"),
        ):
            walk = source[source.index(movement):]
            self.assertIn(grounded, walk)
            self.assertIn(after, walk)
            self.assertLess(walk.index(after), walk.index("remaining."))
            self.assertRegex(walk, r"delta\.(magnitude|length\(\))<\.045f? (&&|and) remaining\.\1<\.045")


if __name__ == "__main__":
    unittest.main()
