"""CPU acceptance for the negotiated atlas, using 1065's independent wire sample."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "bridges/blender/blendity_livelink"))
try:
    import lightmaps
finally:
    sys.path.pop(0)


PAGE = bytes.fromhex(
    "42415031010000000200000000000000" + "00" * 32
    + "000000400000000000000000000000000000803f00000000"
)
BINDING = struct.pack("<4s4Q5f", b"BAB1", 0x0F75D26558CA5EA1, 11, 12, 13, 16, 1, 1, 0, 0)


def replace(data, offset, fmt, value):
    buf = bytearray(data)
    struct.pack_into("<" + fmt, buf, offset, value)
    return bytes(buf)


def bind(page):
    # Recompute the page ID so malformed data reaches validation with a matching binding.
    h = 0xCBF29CE484222325
    for byte in page:
        h = ((h ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return replace(BINDING, 4, "Q", h)


class AtlasPreview(unittest.TestCase):
    def test_bottom_row_is_hdr_red_top_row_green(self):
        self.assertEqual(bind(PAGE), BINDING)
        preview = lightmaps.decode(PAGE, BINDING, BINDING)
        self.assertEqual(preview.rgba.shape, (2, 1, 4))
        self.assertEqual(preview.rgba.tolist(), [[[2, 0, 0, 1]], [[0, 1, 0, 1]]])
        self.assertEqual(preview.st, (1, 1, 0, 0))
        self.assertIs(preview.direct, False)

    def test_direct_lighting_keeps_atlas_scale_and_offset(self):
        page = replace(PAGE, 12, "I", 4)[:48] + struct.pack("<6f", 3, 0, 0, 0, 2, 0)
        st = (0.5, 0.25, 0.125, 0.75)
        binding = bind(page)[:40] + struct.pack("<4f", *st)
        preview = lightmaps.decode(page, binding, binding)
        self.assertIs(preview.direct, True)
        self.assertEqual(preview.st, st)
        self.assertEqual(preview.rgba.tolist(), [[[3, 0, 0, 1]], [[0, 2, 0, 1]]])

    def test_stale_binding_or_replaced_pixels_are_rejected(self):
        current = BINDING[:40] + struct.pack("<4f", 0.25, 0.25, 0.125, 0.125)
        for offset in (4, 12, 20, 28, 36, 40, 44, 48, 52):
            stale = replace(current, offset, "Q" if offset < 36 else "f", 99 if offset < 36 else 0.5)
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                lightmaps.decode(PAGE, current, stale)
        with self.assertRaises(ValueError):
            lightmaps.decode(replace(PAGE, 48, "f", 1), BINDING, BINDING)

    def test_bad_bindings_rejected_even_if_equal(self):
        invalid = [BINDING[:-1], BINDING + b"x", b"BAB2" + BINDING[4:]]
        invalid.extend(replace(BINDING, pos, "Q", 0) for pos in (12, 20, 28))
        invalid.extend(replace(BINDING, pos, "f", value) for pos, value in
                       [(36, 0), (36, float("inf")), (40, -1), (44, 0), (48, float("nan"))])
        for i, binding in enumerate(invalid):
            with self.subTest(index=i), self.assertRaises(ValueError):
                lightmaps.decode(PAGE, binding, binding)

    def test_bad_pages_rejected_even_with_matching_hash(self):
        invalid = [PAGE[:-1], PAGE + b"x", b"BAP2" + PAGE[4:], PAGE[:40],
                   replace(PAGE, 12, "I", 8), replace(PAGE, 16, "Q", 42),
                   replace(PAGE, 4, "I", 0), replace(PAGE, 8, "I", 0xFFFFFFFF),
                   struct.pack("<4s3I", b"BAP1", 2049, 1, 0) + bytes(32 + 2049 * 12)]
        invalid.extend(replace(PAGE, 48, "f", x) for x in (-1, float("nan"), float("inf")))
        for i, page in enumerate(invalid):
            with self.subTest(index=i), self.assertRaises(ValueError):
                lightmaps.decode(page, bind(page), bind(page))

    def test_complete_advanced_channels_are_never_silently_dropped(self):
        direction = replace(PAGE, 12, "I", 1) + struct.pack("<4f", 0.5, 0.5, 1, 1) * 2
        mask = replace(replace(PAGE, 12, "I", 2), 16, "Q", 5) + struct.pack("<8f", *([1] * 8))
        for page in (direction, mask):
            with self.subTest(flags=page[12]), self.assertRaises(ValueError):
                lightmaps.decode(page, bind(page), bind(page))


if __name__ == "__main__":
    unittest.main()
