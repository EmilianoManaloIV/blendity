# SPDX-License-Identifier: GPL-2.0-or-later
"""Contract checks, independent of the transport's read boundaries."""
import hashlib
import itertools
import json
import tempfile
import unittest
from pathlib import Path

import lab


class BindingOracle:
    """Track pending assignments only. A binding does not prove a mesh was applied."""

    def __init__(self):
        self.owners = set()
        self.pages = {}
        self.retired = set()
        self.pending = {}
        self.seen_bindings = set()

    def consume(self, data):
        for message, payload in lab.replay(data):
            kind = message["t"]
            owner = message.get("id")
            page = message.get("page")
            if kind == "object":
                self.owners.add(owner)
            elif kind == "delete":
                self.owners.discard(owner)
                self.pending.pop(owner, None)
            elif kind == "lightmapdrop":
                self.retired.add(page)
                self.pages.pop(page, None)
                self.pending = {k: v for k, v in self.pending.items() if v[0] != page}
            elif kind == "lightmap" and page not in self.retired:
                if len(payload) != 12 * message["width"] * message["height"]:
                    raise ValueError("invalid texel count")
                if self.pages.setdefault(page, payload) != payload:
                    raise ValueError("conflicting duplicate")
            elif kind == "lightmapbind":
                token = owner, message["binding"]
                if token in self.seen_bindings:
                    continue
                self.seen_bindings.add(token)
                if owner in self.owners and page in self.pages:
                    self.pending[owner] = (page, message["binding"])
                elif not page:
                    self.pending.pop(owner, None)


class ReplayTests(unittest.TestCase):
    def test_pairs(self):
        original = lab.CAPTURE.read_bytes()
        self.assertEqual(hashlib.sha256(original).hexdigest(),
                         "473d3e369413b2c0f70c7484369b064df84746a2105cfc3c861fa24eb6edd834")
        reference = list(lab.replay(original, (len(original),)))
        self.assertIn("sync_end", [m["t"] for m, _ in reference])
        self.assertTrue(any(b.startswith(b"glTF") for _, b in reference))
        files = dict(lab.fixtures())
        for sender, receiver in itertools.product(("1.2.4", "1.2.5"), repeat=2):
            name = f"{sender}-to-{receiver}"
            with self.subTest(pair=name):
                request = files[name + ".client"]
                self.assertLess(len(request), 512)
                self.assertEqual("ll125" in json.loads(request), receiver == "1.2.5")
                data = files[name + ".bin"]
                frames = list(lab.replay(data))
                if sender == receiver == "1.2.5":
                    self.assertEqual(frames.pop(1), (dict(t="ll125", v=1, peer="unity-a",
                                                          scene="room", session="s1", ready=True), b""))
                else:
                    self.assertEqual(data, original)
                self.assertEqual(frames, reference)

    def test_downgrade(self):
        original = lab.CAPTURE.read_bytes()
        busy = dict(lab.fixtures())["busy.bin"]
        self.assertIs(list(lab.replay(busy))[1][0]["ready"], False)
        for bad in ("", "1|unity-a|ready|atlas=1,atlas=2", "2|unity-a|ready|atlas=1"):
            request = lab.line(t="client", ll125=bad)
            self.assertEqual(lab.session(lab.NEW, request, original), original)

    def test_interrupt_and_reconnect(self):
        obj, page, bind, _, _ = lab.page_events()
        state = BindingOracle()
        state.consume(obj + page + bind)
        next_page = page.replace(b'"1"', b'"2"')
        for cut in range(1, len(next_page)):
            with self.assertRaises(ValueError):
                state.consume(next_page[:cut])
            self.assertEqual(state.pending, {7: ("1", "1")})
            self.assertEqual(set(state.pages), {"1"})
        fresh = BindingOracle()
        fresh.consume(obj + next_page + bind.replace(b'"1"', b'"2"'))
        self.assertEqual(fresh.pending, {7: ("2", "2")})
        self.assertEqual(set(fresh.pages), {"2"})

    def test_late_and_duplicate(self):
        obj, page, bind, drop, delete = lab.page_events()
        state = BindingOracle()
        state.consume(obj + page + bind + page + bind)
        self.assertEqual(state.pending, {7: ("1", "1")})
        with self.assertRaises(ValueError):
            state.consume(dict(lab.fixtures())["corrupt-page.bin"])
        self.assertEqual(state.pages["1"], page[-12:])
        state.consume(drop + page + bind)
        self.assertFalse(state.pages)
        self.assertFalse(state.pending)
        state = BindingOracle()
        state.consume(obj + page + bind + delete + page + bind)
        self.assertFalse(state.owners)
        self.assertFalse(state.pending)

        state.consume(obj + page + bind)
        self.assertFalse(state.pending)
        state.consume(lab.line(t="lightmapbind", id=7, page="1", binding="2"))
        self.assertEqual(state.pending, {7: ("1", "2")})
        state.consume(lab.line(t="lightmapbind", id=7, page="", binding="3") + bind)
        self.assertFalse(state.pending)

    def test_damage(self):
        files = dict(lab.fixtures())
        for name in ("bad-json.bin", "interrupted.bin"):
            with self.assertRaises(ValueError):
                list(lab.replay(files[name]))
        page = files["page.bin"]
        for bad in (files["corrupt-page.bin"], page + page, b"", page[:-1]):
            with self.assertRaises(ValueError):
                lab.compare(page, bad)
        for bad in (-1, True, 0.0, "0", None):
            with self.assertRaises(ValueError):
                list(lab.replay(lab.line(t="mesh", bin=bad)))
        with self.assertRaises(ValueError):
            list(lab.replay(page, (0,)))

    def test_export(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp) / "Café"
            lab.export(folder)
            manifest = json.loads((folder / "sha256.json").read_text())
            for name, expected in lab.fixtures():
                actual = (folder / name).read_bytes()
                self.assertEqual(hashlib.sha256(actual).hexdigest(), manifest[name])
                self.assertEqual(expected, actual)
            with self.assertRaises(FileExistsError):
                lab.export(folder)
            lab.compare((folder / "page.bin").read_bytes(), dict(lab.fixtures())["page.bin"])


if __name__ == "__main__":
    unittest.main()
