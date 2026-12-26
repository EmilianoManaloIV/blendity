# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU checks for the 1065 example shared with test_bake.gd. No Godot runtime."""
from pathlib import Path
import re
import struct
import unittest

HERE = Path(__file__).resolve().parent
SHADER = HERE.parents[3] / "bridges/godot/addons/blendity_livelink/atlas_preview.gdshader"


class AtlasPreview(unittest.TestCase):
    def test_scene_uses_1065_linear_hdr_page_and_binding(self):
        scene = (HERE / "test_bake.gd").read_text(encoding="utf-8")
        page = struct.pack("<4sIII32x6f", b"BAP1", 1, 2, 0, 2, 0, 0, 0, 1, 0)
        self.assertIn('const PAGE := "' + page.hex() + '"', scene)
        digest = 0xcbf29ce484222325
        for byte in page:
            digest = ((digest ^ byte) * 0x100000001b3) & 0xffffffffffffffff
        self.assertEqual(digest, 0x0f75d26558ca5ea1)
        binding = struct.pack("<4s4Q5f", b"BAB1", digest, 11, 12, 13, 16, 1, 1, 0, 0)
        self.assertIn('binding := "BAB1".to_ascii_buffer()', scene)
        self.assertIn(f"binding.resize({len(binding)})", scene)
        for offset in range(4, 36, 8):
            value, = struct.unpack_from("<Q", binding, offset)
            literal = f"0x{value:016x}" if offset == 4 else str(value)
            self.assertIn(f"binding.encode_s64({offset}, {literal})", scene)
        for offset in (36, 40, 44):
            value, = struct.unpack_from("<f", binding, offset)
            self.assertIn(f"binding.encode_float({offset}, {value:g})", scene)

    def test_shader_samples_raw_rows_without_live_lighting(self):
        shader = re.sub(r"//.*", "", SHADER.read_text(encoding="utf-8"))
        self.assertRegex(shader, r"render_mode\s+[^;]*\bunshaded\b")
        self.assertNotIn("source_color", shader)
        # Row zero contains bottom texels. Undo the mesh's top-left convention
        # before applying ST, or a sub-rectangle can sample a different island.
        self.assertIn("vec2uv=UV2;if(top_left_uv2){uv.y=1.0-uv.y;}"
                      "ALBEDO=texture(linear_page,uv*atlas_st.xy+atlas_st.zw).rgb;",
                      "".join(shader.split()))


if __name__ == "__main__":
    unittest.main()
