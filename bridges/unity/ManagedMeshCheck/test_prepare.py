# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the C5 -> Live Link proof fixture without launching Unity."""

import json
from pathlib import Path
import struct
import tempfile
import unittest

import prepare


def frames(path):
    with path.open("rb") as stream:
        while line := stream.readline():
            header = json.loads(line)
            yield header, stream.read(header.get("bin", 0))


class ManagedMeshFixture(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(dir=Path(__file__).parent)
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name) / "proof"
        prepare.prepare(self.root)

    def check_mesh(self, packet, uid, mode, width):
        h, data = packet
        self.assertEqual(("mesh", uid, "mesh_10", mode, 8, len(data)),
                         tuple(h[k] for k in ("t", "id", "meshSource", "instanceMode", "verts", "bin")))
        magic, version, size, count, kind = struct.unpack_from("<4sIII4s", data)
        self.assertEqual((b"glTF", 2, len(data), b"JSON"), (magic, version, size, kind))
        doc = json.loads(data[20:20 + count])
        self.assertEqual([8, 36], [a["count"] for a in doc["accessors"]])
        self.assertEqual((168, b"BIN\0"), struct.unpack_from("<I4s", data, 20 + count))
        points = struct.unpack_from("<24f", data, count + 28)
        self.assertEqual({-width / 2, width / 2}, set(points[::3]))
        self.assertEqual(set(range(8)), set(struct.unpack_from("<36H", data, count + 124)))

    def test_initial_and_reconnect_snapshots(self):
        for batch, width in (("initial", 3), ("retry", 6)):
            packets = list(frames(self.root / (batch + ".bin")))
            self.assertEqual(14, len(packets))
            self.assertEqual({"t": "sync", "objects": 6}, packets[0][0])
            self.assertEqual("sync_end", packets[7][0]["t"])
            for i in range(6):
                obj = packets[i + 1][0]
                self.assertEqual((10 + i, "Wall " + str(i + 1)), (obj["id"], obj["name"]))
                modes = {4: "frozen", 5: "unlinked"} if batch == "retry" else {}
                self.check_mesh(packets[8 + i], 10 + i, modes.get(i, "follow"), width)

    def test_edits_and_disconnect_inside_next_mesh(self):
        frozen, unlinked = frames(self.root / "detach.bin")
        self.check_mesh(frozen, 14, "frozen", 3)
        self.check_mesh(unlinked, 15, "unlinked", 3)
        for name, width in (("first", 4), ("second", 5), ("final", 7)):
            packet, = frames(self.root / (name + ".bin"))
            self.check_mesh(packet, 10, "follow", width)
        (header, partial), = frames(self.root / "partial.bin")
        full_header, full = list(frames(self.root / "retry.bin"))[8]
        self.assertEqual(full_header, header)
        self.assertEqual(full[:-80], partial)

    def test_existing_directory_is_never_reused(self):
        proof = self.root / "com.blendity.livelink/Tests/Editor/ManagedMeshProof.cs"
        self.assertEqual(Path(__file__).with_name(proof.name).read_bytes(), proof.read_bytes())
        with self.assertRaises(FileExistsError):
            prepare.prepare(self.root)
        prepare.room127.verify(self.root / "room")


if __name__ == "__main__":
    unittest.main()
