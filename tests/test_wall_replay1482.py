# SPDX-License-Identifier: GPL-2.0-or-later
"""Run in the joined checkout with the room127 fixture and managed package."""

import io
import json
from pathlib import Path
import struct
import importlib.util
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class WallReplay(unittest.TestCase):
    def test_retry_preserves_placements_and_winding(self):
        path = ROOT / "bridges/unity/ManagedMeshCheck/prepare.py"
        spec = importlib.util.spec_from_file_location("wall_proof", path)
        prepare = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(prepare)
        with tempfile.TemporaryDirectory(dir=Path(__file__).parent) as scratch:
            proof = Path(scratch) / "frames"
            prepare.prepare(proof)
            wall = prepare.room127.geometry()[0]
            placements = [p for p in prepare.room127.placements() if p["mesh"] == 0]
            for batch, width in (("initial", 3), ("retry", 6)):
                wire = io.BytesIO((proof / (batch + ".bin")).read_bytes())
                self.assertEqual(json.loads(wire.readline()), {"t": "sync", "objects": 6})
                for placement in placements:
                    obj = json.loads(wire.readline())
                    for field in ("position", "rotation", "scale"):
                        self.assertEqual(obj[field], list(placement[field]))
                    self.assertEqual(obj["id"], placement["id"])
                self.assertEqual(json.loads(wire.readline()), {"t": "sync_end"})
                for placement in placements:
                    header = json.loads(wire.readline())
                    self.assertEqual(header["id"], placement["id"])
                    data = wire.read(header["bin"])
                    offset = 28 + struct.unpack_from("<I", data, 12)[0]
                    for x, y, z in wall.vertices:
                        self.assertEqual(data[offset:offset+12], struct.pack("<3f", -x * width / 3, y, z))
                        offset += 12
                    for a, b, c, d in wall.faces:
                        i, j, k, l, m, n = struct.unpack_from("<6H", data, offset)
                        self.assertEqual((i, k, j, l, n, m), (a, b, c, a, c, d))
                        offset += 12
                    self.assertEqual(offset, len(data))
                self.assertEqual(wire.read(), b"")


if __name__ == "__main__":
    unittest.main()
