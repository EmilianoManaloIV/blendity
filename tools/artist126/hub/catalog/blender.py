# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise real Blender dispatch with 1318 native doubles. Run via run.py."""
import json
import subprocess
import sys

from run import ROOT

sys.path.insert(0, str(ROOT / "tests/artist126/catalogblender"))
import test_catalog126 as fixture

fixture.SCOPE = dict(project="a"*32, branch="b"*32, scene="c"*32)
fixture.PAIR = "/".join(fixture.SCOPE.values())


class Joined(fixture.BlenderCatalog):
    def exchange(self, command, revision, lines=b""):
        hello = self.sync.hello("Blender", fixture.PEER, fixture.PAIR)
        return subprocess.run([sys.argv[1], command, fixture.PEER, self.peer["session"],
                               self.mode, str(revision)], input=hello + lines,
                              stdout=subprocess.PIPE, check=True).stdout

    def frames(self, revision):
        session, sync, inventory = map(json.loads, self.exchange("emit", revision).splitlines())
        self.assertEqual(inventory["objects"], ["17"])
        self.assertEqual(inventory["retention_days"], 7)
        return session, sync, inventory

    def dispatch(self, msg):
        self.mirror.dispatch(self.session, self.target, msg, b"")

    def start(self, revision):
        session, sync, inventory = self.frames(revision)
        self.dispatch(session)
        self.dispatch(sync)
        self.snapshot()
        if revision == 10:
            self.mesh(0, 1)
        self.dispatch(inventory)
        self.assertEqual(self.mirror.catalog.days, 7)
        self.assertTrue(self.session.outgoing.endswith(b"\n"))
        self.exchange("ready", revision, self.session.outgoing)

    def exercise(self, choice):
        if choice == "reverse":
            self.mode = "two_way"
        self.start(10)
        if choice == "interrupt":
            self.session.outgoing.clear()
            self.snapshot(end=False)
            with self.assertRaises(ValueError):
                self.dispatch(self.frames(11)[2])
            self.assertFalse(self.session.outgoing)
            self.assertIsNone(self.mirror.catalog.receipt)
            self.assertEqual(json.loads(self.col[self.sync.INVENTORY]), [10, [17]])
            self.snapshot()
            self.dispatch(self.frames(11)[2])
            self.exchange("ready", 11, self.session.outgoing)
            return
        if choice == "edit":
            old = self.target._get(17).data
            self.session.outgoing.clear()
            self.mesh(0.25, 2)
            self.dispatch(self.frames(11)[2])
            self.exchange("ready", 11, self.session.outgoing)
            asset = json.loads(old[self.catalog.TAG])["id"]
            self.assertIn(asset, self.mirror.catalog.recovery)
            self.clock.return_value = fixture.NOW + 8 * fixture.DAY
            old.vertices[0].co[0] += 1
            self.assertEqual(self.execute(self.operator("expire", asset), confirm=True), {"CANCELLED"})
            self.assertTrue(old.use_fake_user)
            self.assertIn(old, self.data.meshes)
            return
        self.locally_remove()
        if choice == "reverse":
            self.assertEqual(self.execute(self.operator(choice, 17)), {"CANCELLED"})
            self.assertEqual(self.execute(self.operator(choice, 17), confirm=True), {"FINISHED"})
            self.assertEqual(self.execute(self.operator("cancel")), {"FINISHED"})
            self.exchange("reverse", 10, self.session.outgoing)
            return
        self.assertEqual(self.missing_choice(choice), {"FINISHED"})
        destination = self.col[self.catalog.DEST]
        self.reconnect("socket-2", reopen=True)
        self.start(11)
        self.assertEqual(self.col[self.catalog.DEST], destination)
        self.assertEqual(self.target._get(17) is None, choice == "unlink")


if __name__ == "__main__":
    for scenario in ("reverse", "interrupt", "edit", "restore", "unlink"):
        case = Joined()
        try:
            case.setUp()
            case.exercise(scenario)
        finally:
            case.doCleanups()
        print("Blender dispatch (native doubles) passed", scenario)
