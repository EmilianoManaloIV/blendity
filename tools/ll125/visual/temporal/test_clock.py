# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic swatches exercise readback validation only, never renderer evidence."""
import struct
import unittest

import replay


CAPTURE = "0000ffff0001fffe0123456789abcdef"
ROWS = {0: (0, 1.1, .375, 0), 66: (1.1, 0, .375, 1.1)}
ROLES = ("sender", "receiver")


def packet(role, tick, nonce=CAPTURE):
    # Include both endpoint codes and a one-step difference in each direction.
    tags = struct.unpack(">8H", bytes.fromhex(nonce))
    if role == "receiver":
        tags = [x ^ 0xffff for x in tags]
    header = f"T1409/1 {role} {nonce}\n".encode("ascii")
    rows = []
    for seconds in ROWS[tick]:
        pixels = [seconds]
        for lane, tag in enumerate(tags):
            red = .125 + seconds / 2 + lane / 64
            pixels.extend((red, 1 - red, tag / 65536))
        rows.append(struct.pack("<25f", *pixels))
    return header, rows


class TemporalReadback(unittest.TestCase):
    def test_both_renderers_consume_four_ordered_samples_at_each_tick(self):
        for role in ROLES:
            for tick in ROWS:
                header, rows = packet(role, tick)
                with self.subTest(role=role, tick=tick):
                    decoded = replay.decode(header + b"".join(rows), role, CAPTURE, tick)
                    self.assertEqual(len(decoded), 4)

    def test_a_changed_clock_receipt_with_static_pixels_proves_nothing(self):
        for role in ROLES:
            header, rows = packet(role, 66)
            for sample in (1, 2, 3):
                with self.subTest(role=role, sample=sample), self.assertRaises(ValueError):
                    stale = rows.copy()
                    stale[sample] = rows[sample][:4] + rows[sample-1][4:]
                    replay.decode(header + b"".join(stale), role, CAPTURE, 66)

    def test_clock_and_output_must_return_to_the_original_after_the_counterfactual(self):
        for role in ROLES:
            header, (a, b, c, restored) = packet(role, 0)
            for case, records in enumerate(((a, b, c), (a, b, c, c), (a, c, b, restored),
                                             (a, b, b, restored), (a, b, c, b[:4] + restored[4:]))):
                with self.subTest(role=role, case=case), self.assertRaises(ValueError):
                    replay.decode(header + b"".join(records), role, CAPTURE, 0)

    def test_restoration_must_be_exact_even_inside_the_color_tolerance(self):
        header, rows = packet("sender", 0)
        damaged = bytearray(header + b"".join(rows))
        # Next float above .125 remains inside the shader tolerance.
        struct.pack_into("<f", damaged, len(header) + 304, .125 + 2**-26)
        with self.assertRaises(ValueError):
            replay.decode(bytes(damaged), "sender", CAPTURE, 0)

    def test_relabelled_pixels_cannot_change_renderer_capture_or_tick(self):
        for role in ROLES:
            header, rows = packet(role, 66)
            other = "sender" if role == "receiver" else "receiver"
            for name, replacement in (("tick", packet(role, 0)), ("role", packet(other, 66)),
                                      ("last nonce bit", packet(role, 66, CAPTURE[:-1] + "e"))):
                with self.subTest(role=role, name=name), self.assertRaises(ValueError):
                    replay.decode(header + b"".join(replacement[1]), role, CAPTURE, 66)
            with self.assertRaises(ValueError):
                replay.decode(packet(other, 66)[0] + b"".join(rows), role, CAPTURE, 66)

    def test_malformed_files_and_unknown_bindings_are_rejected(self):
        header, rows = packet("sender", 0)
        raw = header + b"".join(rows)
        for case, damaged in enumerate((b"", raw[:-1], raw + b"\0", raw.replace(b"1409/1", b"1409/2"),
                                        header + bytes(400), header + b"".join(rows)[::-1])):
            with self.subTest(case=case), self.assertRaises(ValueError):
                replay.decode(damaged, "sender", CAPTURE, 0)
        for role, nonce, tick in (("unknown", CAPTURE, 0), ("sender", CAPTURE.upper(), 0),
                                  ("sender", CAPTURE, False), ("sender", CAPTURE, 1)):
            with self.subTest(role=role, nonce=nonce, tick=tick), self.assertRaises(ValueError):
                replay.decode(f"T1409/1 {role} {nonce}\n".encode() + b"".join(rows), role, nonce, tick)

    def test_every_lane_and_channel_including_time_must_be_finite_and_correct(self):
        header, rows = packet("receiver", 66)
        for index in range(25):
            for value in (float("nan"), float("inf"), -float("inf"), -.25):
                damaged = bytearray(header + b"".join(rows))
                struct.pack_into("<f", damaged, len(header) + 100 + index * 4, value)
                with self.subTest(index=index, value=value), self.assertRaises(ValueError):
                    replay.decode(bytes(damaged), "receiver", CAPTURE, 66)


if __name__ == "__main__":
    unittest.main()
