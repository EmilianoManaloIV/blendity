// SPDX-License-Identifier: GPL-2.0-or-later
shader_type spatial;
render_mode unshaded, fog_disabled;

uniform sampler2D linear_page : filter_nearest, repeat_disable;
uniform vec4 atlas_st;
uniform bool top_left_uv2;

void fragment() {
    vec2 uv = UV2;
    if (top_left_uv2) {
        uv.y = 1.0 - uv.y;
    }
    // BAP1 bottom row is texture row zero. No image flip or sRGB conversion.
    ALBEDO = texture(linear_page, uv * atlas_st.xy + atlas_st.zw).rgb;
}
