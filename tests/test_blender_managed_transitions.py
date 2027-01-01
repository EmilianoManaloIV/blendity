# SPDX-License-Identifier: GPL-2.0-or-later
"""Paired Blender regressions driven through the revision receiver."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path.cwd() / "bridges/blender"))
import test_managed_geometry as fixture


class ManagedTransitions(unittest.TestCase):
    def setUp(self):
        self.room = fixture.ManagedGeometry()
        self.room.setUp()
        self.addCleanup(self.room.doCleanups)
        self.room.send(rev=1)
        self.room.send(18, rev=1)

    def deliver(self, oid, source, rev, x):
        msg = dict(fixture.MESH, id=oid, meshSource=source, instanceMode="follow",
                   revision126=dict(type="revision126", project="p", branch="b", scene="s",
                                    object=str(oid), component="mesh", asset="", op="final",
                                    revision=str(rev)))
        self.room.mirror.revision(self.room.target, msg, fixture.room_glb(x))

    def test_freezing_lowest_id_leaves_the_new_canonical_placement_live(self):
        room = self.room
        room.send(17, mode="frozen", rev=2)
        self.deliver(18, "mesh_18", 3, .5)
        self.assertEqual(room.a.data.co[0], 0)
        self.assertEqual(room.b.data.co[0], .5)
        self.assertIsNot(room.a.data, room.b.data)

    def test_follower_packet_cannot_undo_a_newer_canonical_edit(self):
        room = self.room
        room.send(17, x=.5, rev=5)
        try:
            self.deliver(18, "mesh_17", 3, .25)
        except ValueError:
            pass
        self.assertEqual(room.a.data.co[0], .5)
        self.assertIs(room.a.data, room.b.data)

    def test_override_blocks_shared_write_without_consuming_revision(self):
        room = self.room
        room.b["blendity_override"] = True
        with self.assertRaises(ValueError):
            room.send(17, x=.5, rev=2)
        self.assertEqual(room.b.data.co[0], 0)
        del room.b["blendity_override"]
        room.send(17, x=.5, rev=2)
        self.assertEqual(room.b.data.co[0], .5)


if __name__ == "__main__":
    unittest.main()
