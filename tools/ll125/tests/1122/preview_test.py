# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU: py -B tools/ll125/tests/1122/preview_test.py

Hub only, run in two processes using a new absolute scratch filename:
blender -b --factory-startup --python-exit-code 1 -P preview_test.py -- save PATH.blend
blender -b --factory-startup --python-exit-code 1 -P preview_test.py -- reopen PATH.blend
"""
from itertools import product
import json
from pathlib import Path
import sys
from types import ModuleType, SimpleNamespace
import unittest

BRIDGE = Path(__file__).resolve().parents[4] / "bridges" / "blender"
sys.path.insert(0, str(BRIDGE))
if "bpy" not in sys.modules:
    package = ModuleType("blendity_livelink")
    package.__path__ = [str(BRIDGE / "blendity_livelink")]
    sys.modules[package.__name__] = package

from vg124_test import AC, AUDIO, GROUP, PART, ROOM
from blendity_livelink import vg124, volume_preview as vp

LOOK = dict(AUDIO, purpose="post_processing", fields={"exposure": dict(type="number", value=2)})
TRUST = [("100", LOOK, True)]
LOCAL = ROOM["local"][:12] + [4, 5, 6, 1]
BOX = dict(ROOM, local=LOCAL, enabled=True)
SNAP = dict(GROUP, profiles=["42"], effects=[LOOK], weight=.25,
            members=[PART, BOX, dict(ROOM, id="33")])


class Owner(dict):
    type = "EMPTY"

    def __init__(self, properties):
        super().__init__(properties)
        self.matrix_world = [(2, 0, 0, 10) if self["blendity_id"] == 11 else (1, 0, 0, 0),
                             (0, 1, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1)]


def check_complete(scene):
    report = vp.inspect_group(scene, "100", TRUST)
    assert not report.warnings, report.warnings
    assert set(report.boundaries) == {("31", "1"), ("32", "0")}
    # AC2 is already glTF. Native analytic X is reflected before owner scale and translation.
    assert set(report.boundaries["31", "1"]) == set(product((-1.5, -.5), (-4.5, -1.5), (1, 3)))
    assert set(report.boundaries["32", "0"]) == set(product((0, 4), (-9, -3), (3, 7)))
    assert scene.view_settings.exposure == -1
    with vp.preview(scene, "100", TRUST) as active:
        assert active.exposure_ev == .5 and scene.view_settings.exposure == -.5
    assert scene.view_settings.exposure == -1
    owner = next(obj for obj in scene.objects if obj.get("blendity_id") == 10)
    assert owner["manual"] == "keep" and json.loads(owner["blendity_collider"]) == AC


class Preview(unittest.TestCase):
    def setUp(self):
        self.objects = {10: Owner(dict(blendity_id=10, manual="keep", blendity_collider=json.dumps(AC))),
                        11: Owner(dict(blendity_id=11))}
        self.scene = SimpleNamespace(objects=self.objects.values(), view_settings=SimpleNamespace(exposure=-1))
        self.link = vg124.Receiver(self.objects.get)
        self.link.accept(SNAP)

    def inert(self, bindings=TRUST):
        with vp.preview(self.scene, "100", bindings) as report:
            self.assertTrue(report.warnings)
            self.assertEqual(report.exposure_ev, 0)
            self.assertEqual(self.scene.view_settings.exposure, -1)

    def test_offline_roundtrip(self):
        saved = json.dumps(list(self.objects.values()))
        self.scene.objects = [Owner(row) for row in reversed(json.loads(saved))]
        check_complete(self.scene)
        self.assertEqual(json.dumps(self.scene.objects[::-1]), saved)
        self.scene.objects.pop()
        self.inert()

    def test_rotated_analytic_box_and_all_triggers(self):
        # Rotate 90 degrees about native Z before reflecting X.
        rotated = [0, 1, 0, 0, -1, 0, 0, 0] + LOCAL[8:]
        self.link.accept(dict(SNAP, seq="2", members=[dict(BOX, local=rotated),
                                                    dict(PART, shape="all", part="0")]))
        report = vp.inspect_group(self.scene, "100", TRUST)
        self.assertFalse(report.warnings)
        self.assertEqual(set(report.boundaries), {("31", "1"), ("32", "0")})
        self.assertEqual(set(report.boundaries["32", "0"]), set(product((-2, 6), (-9, -3), (4, 6))))

    def test_collapsed_nonfinite_and_out_of_range(self):
        owner = self.objects[11]
        original = owner.matrix_world[0]
        for scale in (0, float("nan"), float("inf")):
            owner.matrix_world[0] = (scale, 0, 0, 10)
            self.inert()
        owner.matrix_world[0] = original
        self.scene.view_settings.exposure = 32
        with vp.preview(self.scene, "100", TRUST) as report:
            self.assertTrue(report.warnings)
            self.assertEqual(self.scene.view_settings.exposure, 32)

    def test_bindings(self):
        changed = dict(LOOK, fields={"exposure": dict(type="number", value=3)})
        for bindings in ([], TRUST * 2, [("100", LOOK, False)], [("101", LOOK, True)],
                         [("100", changed, True)], [("100", dict(LOOK, key="other"), True)]):
            with self.subTest(bindings=bindings):
                self.inert(bindings)

    def test_unsupported_and_disabled(self):
        for i, changes in enumerate((dict(enabled=False), dict(cameras=False), dict(mask=0),
                                     dict(members=[ROOM]), dict(effects=[]), dict(effects=[AUDIO])), 2):
            with self.subTest(changes=changes):
                self.link.accept(dict(SNAP, seq=str(i), **changes))
                self.inert([("100", AUDIO if changes.get("effects") == [AUDIO] else LOOK, True)])

    def test_exception_and_local_edit(self):
        view = self.scene.view_settings
        with self.assertRaisesRegex(RuntimeError, "capture"):
            with vp.preview(self.scene, "100", TRUST):
                self.assertEqual(view.exposure, -.5)
                raise RuntimeError("capture")
        self.assertEqual(view.exposure, -1)
        with vp.preview(self.scene, "100", TRUST):
            view.exposure = 4
        self.assertEqual(view.exposure, 4)

    def test_owner_replaced_mid_transfer(self):
        first = dict(SNAP, seq="2", count=2, members=[BOX])
        self.link.accept(first)
        self.inert()
        self.link.invalidate(11)
        self.objects[11] = Owner(dict(blendity_id=11))
        self.link.accept(dict(first, index=1, members=[PART]))
        self.inert()
        self.link.accept(dict(SNAP, seq="3"))
        check_complete(self.scene)

    def test_stale_collider_and_recovery(self):
        first = dict(SNAP, seq="2", count=2, members=[PART])
        self.link.accept(first)
        self.objects[10]["blendity_collider"] = json.dumps(dict(AC, source="7"))
        with self.assertRaises(ValueError):
            self.link.accept(dict(first, index=1, members=[BOX]))
        self.inert()
        self.objects[10]["blendity_collider"] = json.dumps(AC)
        self.link.accept(dict(SNAP, seq="3"))
        check_complete(self.scene)
        self.objects[10]["blendity_collider"] = json.dumps(dict(AC, source="9"))
        self.inert()

    def test_overlapping_groups_recursive_removal(self):
        def lookup(oid):
            if deleting and oid == 10 and oid in self.objects:
                del self.objects[10]
                link.invalidate(10)
            return self.objects.get(oid)

        deleting = False
        link = vg124.Receiver(lookup)
        link.accept(SNAP)
        link.accept(dict(SNAP, group="101"))
        deleting = True
        link.invalidate(11)
        self.assertNotIn(10, self.objects)
        self.assertNotIn(vg124.KEY, self.objects[11])
        self.inert()

    def test_saved_owner_identity_requires_canonical_decimal(self):
        owner = self.objects[11]
        for invalid in (11.5, "011", "+11", " 11", "1_1"):
            with self.subTest(owner_id=invalid):
                owner["blendity_id"] = invalid
                self.inert()
        owner["blendity_id"] = "11"
        check_complete(self.scene)

    def test_offline_header_type_changed(self):
        owner = self.objects[11]
        data = json.loads(owner[vg124.KEY])
        data["groups"][0]["effects"][0]["version"] = True
        owner[vg124.KEY] = json.dumps(data)
        self.inert()


def blender(bpy, mode, filename):
    path = Path(filename)
    assert path.is_absolute() and path.suffix == ".blend"
    if mode == "save":
        from blendity_livelink.apply import Applier
        assert not path.exists()
        scene = bpy.context.scene
        count = len(scene.objects)
        link = Applier(scene)
        for oid in (10, 11):
            link.apply(dict(t="object", id=oid, position=[0]*3, rotation=[0, 0, 0, 1], scale=[1]*3))
        link.objects[11].location.x = 10
        link.objects[11].scale.x = 2
        link.objects[10]["manual"] = "keep"
        scene.view_settings.exposure = -1
        link.apply(AC)
        link.apply(SNAP)
        bpy.context.view_layer.update()
        assert len(scene.objects) == count + 2
        scene["fixture_count"] = len(scene.objects)
        assert bpy.ops.wm.save_as_mainfile(filepath=str(path), check_existing=False) == {"FINISHED"}
    else:
        assert mode == "reopen" and path.is_file()
        assert bpy.ops.wm.open_mainfile(filepath=str(path)) == {"FINISHED"}
        bpy.context.view_layer.update()
        scene = bpy.context.scene
        check_complete(scene)
        assert len(scene.objects) == scene["fixture_count"]
        assert all(obj.rigid_body is None and not any(m.type == "COLLISION" for m in obj.modifiers) for obj in scene.objects
                   if "blendity_id" in obj)
    print("1122", mode, "passed", path)


if __name__ == "__main__":
    if "bpy" in sys.modules:
        blender(sys.modules["bpy"], *sys.argv[sys.argv.index("--") + 1:])
    else:
        unittest.main(verbosity=2)
