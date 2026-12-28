"""Exercise full-frame extraction without allocating a whole engine matrix."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import check


class FrameTests(unittest.TestCase):
    def test_frame_samples(self):
        with TemporaryDirectory() as tmp:
            folder = Path(tmp).resolve()
            row = dict(receiver_version="test", hardware="cpu", project_copy="temporary",
                       command="test", camera="fixed", fixture_sha256="a" * 64,
                       offline_restart=True)
            for phase in ("before", "after", "offline"):
                for asset in ("native", "A", "B"):
                    (folder / f"{phase}-{asset}.bin").write_bytes(b"test")
                patches = bytes(range(12))
                (folder / f"{phase}.ppm").write_bytes(check.HEADER + patches)
                with (folder / f"{phase}-frame.ppm").open("wb") as stream:
                    stream.write(b"P6\n1920 1080\n255\n")
                    start = stream.tell()
                    stream.truncate(start + 6220800)
                    for i, pos in enumerate((518880, 519840, 1555680, 1556640)):
                        stream.seek(start + 3 * pos)
                        stream.write(patches[i * 3:i * 3 + 3])
            check.capture(folder, row)
            (folder / "offline.ppm").write_bytes(check.HEADER + bytes(12))
            with self.assertRaisesRegex(ValueError, "offline frame"):
                check.capture(folder, row)
