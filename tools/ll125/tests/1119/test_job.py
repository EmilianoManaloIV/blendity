# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise callback ordering without starting Blender."""
import importlib.util
from pathlib import Path
import sys
from types import SimpleNamespace as NS
import unittest
from unittest.mock import Mock, patch


def load_module(bpy):
    folder = Path(__file__).resolve().parents[4] / "bridges/blender/blendity_livelink"
    spec = importlib.util.spec_from_file_location("fixture.native_bake", folder / "native_bake.py")
    module = importlib.util.module_from_spec(spec)
    with patch.dict(sys.modules, {"bpy": bpy, "fixture.lightmaps": NS(check_uv=Mock())}):
        spec.loader.exec_module(module)
    return module


class Jobs(unittest.TestCase):
    def setUp(self):
        self.handlers = NS(object_bake_complete=[], object_bake_cancel=[])
        self.bpy = Mock()
        self.bpy.app.background = False
        self.bpy.app.handlers = self.handlers
        self.bpy.app.is_job_running.return_value = False
        self.module = load_module(self.bpy)

    def test_render_visibility(self):
        def layer(*items, children=(), hidden=False, exclude=False):
            return NS(collection=NS(objects=items, hide_render=hidden), exclude=exclude,
                      holdout=False, indirect_only=False, children=children)
        light = NS(hide_render=False, hide_viewport=True)
        other = NS(hide_render=False)
        root = layer(light, NS(hide_render=True), children=(
            layer(children=[layer(other)], hidden=True), layer(other, exclude=True)))
        self.assertEqual(list(self.module._render_objects(root)), [light])

    def test_completion_and_cancellation(self):
        for success in (True, False):
            image, done, target, cleanup = Mock(), Mock(), object(), Mock()

            def stage(stack, *_):
                stack.callback(cleanup)
                return image, {"object": target}

            self.module._stage = stage
            self.module._run = Mock(return_value={'RUNNING_MODAL'})
            self.module.begin(None, None, done)
            poll = self.bpy.app.timers.register.call_args.args[0]
            self.handlers.object_bake_complete[0](object())
            callbacks = (self.handlers.object_bake_complete if success
                         else self.handlers.object_bake_cancel)
            callbacks[0](target)
            self.bpy.app.is_job_running.return_value = True
            self.assertGreater(poll(), 0)
            cleanup.assert_not_called()
            self.bpy.app.is_job_running.return_value = False
            self.assertIsNone(poll())
            cleanup.assert_called_once()
            self.assertFalse(self.handlers.object_bake_complete or self.handlers.object_bake_cancel)
            if success:
                image.pack.assert_called_once()
                done.assert_called_once_with(image, None)
            else:
                image.pack.assert_not_called()
                self.bpy.data.images.remove.assert_called_once_with(image)
                self.assertIsNone(done.call_args.args[0])
                self.assertIsInstance(done.call_args.args[1], RuntimeError)


if __name__ == "__main__":
    unittest.main()
