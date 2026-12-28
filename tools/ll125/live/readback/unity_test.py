"""CPU-only source contract checks. Set UNITY_PROBE to the patched JoinedProbe.cs."""
import os
from pathlib import Path
import re
import unittest

SOURCE = Path(__file__).with_name("unity.cs").read_text(encoding="utf-8")


def contract(code):
    # Guard known unsafe shortcuts in the scratch adapter. Runtime evidence is separate.
    fields = re.findall(r'data\["(\w+)"\] = ', code)
    required = "x rgb intensity fov group_id enabled box_id victim_id victim_id positions uv2"
    if sorted(fields) != sorted(required.split()):
        raise ValueError("measurement shape")
    if re.findall(r'\.GetString\("(.*?)"\)', code) != ["group_id"] or code.count("source.") != 1:
        raise ValueError("source lookup")
    for expression in (
        'data["x"] = Mathf.Abs(box.transform.position.x)',
        'data["intensity"] = lamp.intensity',
        'camera && !camera.orthographic',
        'data["fov"] = camera.fieldOfView',
        'var linear = color.linear',
        'data["rgb"] = new[] { linear.r, linear.g, linear.b }',
        'data["group_id"] = matches[0].GroupId',
        'data["enabled"] = matches[0].Active',
        'matches.Length != 1',
        'data["box_id"] = Id(link.Id)',
        'if (!mesh.isReadable) return',
        'data["positions"] = mesh.vertices.Select(XYZ)',
        'var uv = mesh.uv2',
        'uv.Length == mesh.vertexCount',
        '!mesh.HasVertexAttribute(UnityEngine.Rendering.VertexAttribute.TexCoord1)',
        'Resources.FindObjectsOfTypeAll<GameObject>()',
        'o && o.scene.isLoaded',
        'victim > 0 && !links.Any(l => l.Id == victim)',
        'if (victim == link.Id) data["victim_id"] = Id(link.Id)',
        'if (current == originalControl && LiveLinkClient.Connected && app.Bound)',
        'extra["local"] = current',
        '["seq"] = editorTicks',
        '["binding"] = app.Scene',
        '["peer"] = app.Peer',
        'File.Move(path + ".tmp", path)',
    ):
        if expression not in code:
            raise ValueError(expression)
    if code.count("links.Count(l => l.Id == link.Id) != 1") != 2:
        raise ValueError("ambiguous owner")


class UnityReadback(unittest.TestCase):
    def test_native_sources_and_fail_closed_guards(self):
        contract(SOURCE)

    def test_reject_shortcuts(self):
        for before, after in [
            ("mesh.uv2", "mesh.uv"),
            ("!mesh.HasVertexAttribute", "true || mesh.HasVertexAttribute"),
            ("victim > 0", "true"),
            ("!links.Any(l => l.Id == victim)", "true"),
            ("current == originalControl", "true"),
            ("matches[0].Active", 'source.GetString("enabled")'),
            ("box.transform.position.x", "box.transform.localPosition.x"),
            ("links.Count(l => l.Id == link.Id) != 1", "false"),
            ("lamp.intensity", "1"),
        ]:
            with self.subTest(before=before), self.assertRaises(ValueError):
                contract(SOURCE.replace(before, after))

    def test_patched_probe(self):
        path = Path(os.environ.get("UNITY_PROBE", Path(__file__).parents[1] / "probes/JoinedProbe.cs"))
        code = path.read_text(encoding="utf-8")
        if "UNITY_PROBE" not in os.environ and "UnityReadback" not in code:
            self.skipTest("set UNITY_PROBE to check scratch call sites")
        calls = ["UnityReadback.Begin();", "LiveLinkClient.Connect(", '"read" + index',
                 "var app = LiveLinkClient.Applier;",
                 "UnityReadback.Write(root, index, JsonUtility.ToJson(row), app);", "index++;"]
        offsets = [code.index(call) for call in calls]
        self.assertEqual(offsets, sorted(offsets))
        self.assertEqual(code.count("UnityReadback."), 2)
        self.assertNotIn("File.WriteAllText", code)


if __name__ == "__main__":
    unittest.main()
