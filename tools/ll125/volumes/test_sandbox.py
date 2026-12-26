# SPDX-License-Identifier: GPL-2.0-or-later
"""Read archived raw stages without creating live evidence or starting engines."""
import argparse

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import sandbox
import link_sender


class Sandbox(unittest.TestCase):
    def test_regression(self):
        errors = sandbox.normalize(ARCHIVE, BASE/"sources", "a"*40, "b"*64)
        self.assertEqual(errors, {})

    def test_incomplete(self):
        for case, stage, change in [
            ("mixed", "godot-2", lambda row: row.pop("syncEvents")),
            ("mixed", "unity-3", lambda row: row.pop("actions")),
            ("northlight", "blender-1", lambda row: row.update(support=[True]*48)),
            ("northlight", "godot-2", lambda row: row["worldEvents"].append("Enter")),
        ]:
            def altered(path):
                data = sandbox.vg.read(path)
                if path.stem == stage:
                    change(data)
                return data

            with self.subTest(stage=stage), patch.object(sandbox, "read", altered):
                with self.assertRaises((KeyError, ValueError)):
                    sandbox.collect(ARCHIVE/case, stage.split("-")[0], case)

    def test_link_plan(self):
        with TemporaryDirectory(dir=BASE.parent) as directory:
            root = Path(directory)
            obj = root/"build/obj_release"
            obj.mkdir(parents=True)
            for target in ("stage.json", "sender.cpp"):
                sandbox.shutil.copyfile(BASE/target, root/target)
            sandbox.shutil.copyfile(sandbox.ROOT/"build.bat", root/"build.bat")
            sandbox.write(root/"revision.txt", sandbox.read(root/"stage.json")["revision"])
            sandbox.write(obj/"sources.rsp", '"src/test.cpp"\n')
            with self.assertRaises(ValueError):
                link_sender.plan(root, root)
            (obj/"test.obj").touch()
            link_sender.plan(root, root)
            link = (root/"link.bat").read_text()
            self.assertIn("sender.exe", link)
            self.assertIn(":lib\n", link)
            self.assertNotIn("call :deploy", link)
            self.assertNotIn("xcopy", link)
            self.assertIn("test.obj", (root/"objects.rsp").read_text())

    def test_launcher(self):
        with TemporaryDirectory(dir=BASE.parent) as directory:
            root = Path(directory)
            revision = sandbox.read(BASE/"stage.json")["revision"]
            names = ["sender", *sandbox.vg.ENGINES]
            args = argparse.Namespace(base=root, revision=revision, dlls=root/"dlls",
                                      **{n: root/n for n in names})
            seen = []

            def fake(cmd, env, cwd, **kwargs):
                name = cmd[0].name
                seen.append(name)
                self.assertEqual(str(args.dlls) in env["PATH"], name == "sender")
                if name == "sender":
                    sandbox.write(cwd/"port.txt", "5000")
                    sandbox.write(cwd/"probe-revision.txt", revision)
                return unittest.mock.Mock(returncode=0, poll=lambda: 0)

            with patch.object(sandbox.subprocess, "Popen", fake):
                sandbox.launch(args, root/"mixed")
            self.assertEqual(set(seen), set(names))
            self.assertEqual(sandbox.read(root/"mixed/exit.json"), dict.fromkeys(names, 0))

    def test_staged_files(self):
        manifest = sandbox.read(BASE/"stage.json")
        for relative, expected in manifest["files"].items():
            self.assertEqual(sandbox.sha(BASE/relative), expected)
        for path in BASE.glob("*.py"):
            compile(path.read_bytes(), str(path), "exec")
        for folder in ("Live", "Unity", "bridges/blender", "bridges/godot"):
            self.assertTrue((BASE/folder).is_dir())


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("base", type=Path)
    parser.add_argument("archive", type=Path)
    args = parser.parse_args()
    BASE, ARCHIVE = args.base.resolve(), args.archive.resolve()
    unittest.main(argv=[__file__])
