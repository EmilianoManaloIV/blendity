import runpy
import sys
from types import SimpleNamespace as NS
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from contextlib import redirect_stdout
import io

import accept
import native


def sample(engine):
    # Independent native coordinate examples for a translated panel.
    x, y, z, offset = {
        "Godot": ([-1, 0, 0], [0, 1, 0], [0, 0, 1], [-3, 0, 0]),
        "Blender": ([-1, 0, 0], [0, 0, 1], [0, -1, 0], [-3, 0, 0]),
        "Unreal": ([0, 100, 0], [0, 0, 100], [1, 0, 0], [0, 300, 0]),
        "Unity": ([1, 0, 0], [0, 1, 0], [0, 0, 1], [3, 0, 0]),
    }[engine]
    origin = [0, 0, 0]
    xy = [u+v for u, v in zip(x, y)]
    reverse = engine in ("Unreal", "Blender")
    flip = engine in ("Unreal", "Godot")
    p = origin + xy + x + origin + y + xy if reverse else origin + x + xy + origin + xy + y
    world = [1, 0, 0, offset[0], 0, 1, 0, offset[1], 0, 0, 1, offset[2]]
    uv = [[0, 0], [1, 1], [1, 0], [1, 0], [1, 1], [0, 1]] if reverse else [
        [0, 0], [1, 0], [1, 1], [1, 0], [0, 1], [1, 1]]
    unit = 100 if engine == "Unreal" else 1
    sign = -1 if reverse else 1
    tangent = [i/unit for i in x] + [sign]
    raw = dict(engine=engine,
                a=dict(mesh="19", materials=["paint", "trim"], world=world, p=p, n=z*6,
                       t=tangent*3 + [-v for v in tangent]*3, slots=[0, 1],
                       uv0=[v for u, w in uv for v in (u, 1-w if flip else w)]),
                b=dict(mesh="19", materials=["paint", "local"], world=world))
    raw["b"] = {**raw["a"], **raw["b"]}
    return raw


class Native(unittest.TestCase):
    def test_axes(self):
        baseline = accept.fixture()["baseline"]
        for engine in accept.ENGINES:
            with self.subTest(engine=engine):
                actual = native.normalize(sample(engine))
                self.assertEqual(actual["b"]["world"], baseline["b"]["world"])
                self.assertTrue(actual["sharedMesh"])
                for key, value in actual["panel"].items():
                    self.assertEqual(value, baseline["panel"][key])
                self.assertNotIn("uv2", actual["panel"])

    def test_failures(self):
        data = sample("Unity")
        data["a"]["p"] = list(data["a"]["p"])
        data["a"]["p"][3:9] = [1, 1, 0, 1, 0, 0]
        with self.assertRaises(ValueError):
            native.normalize(data)
        data["b"]["p"] = data["a"]["p"]
        state = native.normalize(data)
        self.assertNotEqual(state["panel"]["positions"], accept.fixture()["baseline"]["panel"]["positions"])
        with self.assertRaises(ValueError):
            native.supplement(state, {"panel": {"positions": []}})
        with self.assertRaises(ValueError):
            native.normalize(dict(data, b=sample("Unity")["a"]))
        data["a"]["p"].pop()
        with self.assertRaises(ValueError):
            native.normalize(data)

    def test_static_skin_and_sibling(self):
        data = sample("Unreal")
        data["skin"] = {"p": [0, 0, 0, 0, 0, 100, 0, 100, 0]}
        data["a"]["materials"][0] = "MID_1"
        state = native.normalize(data, {"MID_1": "paint"})
        self.assertEqual(state["a"]["materials"][0], "paint")
        self.assertEqual(state["skin"]["posed"], [[0, 0, 0], [1, 0, 0], [0, 1, 0]])
        data["b"]["p"] = []
        with self.assertRaises(ValueError):
            native.normalize(data)

    def test_partial_report(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for stage in native.STAGES:
                (root / (stage + ".json")).write_text(json.dumps(sample("Blender")))
            output = root / "observed.json"
            with patch("sys.argv", ["native", folder, "a"*40, str(output)]), redirect_stdout(io.StringIO()):
                self.assertEqual(native.main(), 1)
                with self.assertRaises(FileExistsError):
                    native.main()
            self.assertIn("states.reopened.calibration missing", accept.failures(native.read(output)))
            (root / "baseline.extra.json").write_text(json.dumps({"skin": {"weights": []}}))
            with patch("sys.argv", ["native", folder, "a"*40, str(output)]), self.assertRaises(SystemExit):
                with patch("sys.stderr", io.StringIO()):
                    native.main()

    def test_blender_channels(self):
        bpy = NS(context=NS(evaluated_depsgraph_get=lambda: None))
        with patch.dict(sys.modules, {"bpy": bpy}):
            scalar = runpy.run_path(str(Path(__file__).with_name("probe_blender.py")))["scalar"]
        image = NS(colorspace_settings=NS(name="Non-Color"), pixels=[.2, .4, .8, .6])
        source = NS(from_node=NS(type="TEX_IMAGE", image=image), from_socket=NS(name="Color"))
        red, green = NS(name="Red"), NS(name="Green")
        split = NS(type="SEPARATE_COLOR", mode="RGB", outputs=[red, green], inputs=[NS(links=[source])])
        socket = NS(is_linked=True, links=[NS(from_node=split, from_socket=green)])
        shader = NS(type="BSDF_PRINCIPLED", inputs={"Roughness": socket})
        output = NS(type="OUTPUT_MATERIAL", is_active_output=True,
                    inputs={"Surface": NS(links=[NS(from_node=shader)])})
        mat = NS(node_tree=NS(nodes=[output]))
        self.assertEqual(scalar(mat, "Roughness"), .4)
        split.mode = "HSV"
        self.assertIsNone(scalar(mat, "Roughness"))
        split.mode = "RGB"
        source.from_socket.name = "Alpha"
        self.assertIsNone(scalar(mat, "Roughness"))


if __name__ == "__main__":
    unittest.main()
