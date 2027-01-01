# Project exports in 1.2.7

Open Edit > Preferences > Project exports. Choose an asset type, then a format or size. The text at the right identifies the source of the suggested value. Inherit removes one preference. Reset category removes this project's choices for that type. Hub profiles remain separate. Higher priority engine, asset and platform fields still take precedence during Live Link. The Live Link inspector reports negotiated results.

| Category | Manual path | Unity, Unreal, Godot and Blender |
| --- | --- | --- |
| Color textures | Export Textures packs PNG or JPEG from 8-bit surfaces. Confirm JPEG precision and alpha loss in that dialog or cancel. | PNG, JPEG or linear FLOAT EXR, limited to negotiated codecs and pixel type. |
| Normal, material and mask maps | Export Textures supports separate sizes and PNG compression. JPEG color sets retain lossless data maps. | Normal and packed roles have separate defaults. JPEG data transfer is refused. |
| Baked lightmaps | Internal lighting cache files use Radiance HDR. Changing a preference never rewrites existing bakes. | Scene Atlas uses linear HDR with original chart layout. A smaller cap requires a rebake. The standalone EXR page encoder is not a scene atlas transport. |
| Meshes | Choosing a default adds a File > Export shortcut for OBJ, FBX, GLB, glTF, STL, PLY or USDA. Existing explicit formats remain available. | Native geometry messages have no interchangeable file type. |
| Rig and animation | The animation shortcut starts GLB or glTF with skinning enabled. | Native messages depend on adapter capabilities. |
| Still renders | Save Render suggests PNG, JPEG, HDR or library-enabled EXR. Explicit file names win. Scene dimensions and sequence settings remain authoritative. | No still-render file selector in the transport. |
| Environment, scene packages, embedded material maps and scripts | HDRI source assets, engine packages, embedded maps and code retain their authoring formats. No new independent format picker. | Capability-specific data and references. Project defaults do not authorize code conversion. |

Implementation references include project_settings.cpp (fields), export_preferences.cpp (resolve), export_session.cpp (target), livelink.cpp (texture jobs), livelink_window.cpp (atlas_control), smart_material.cpp (export_texture_set), paint.cpp (export_textures_command), editor.cpp (File and Preferences), and render_view.cpp (Save Render). Tests in test_export_session.cpp cover category precedence, sizes and refusal before JPEG writes. Native adapter qualification and full interactive coverage are separate from these checks.
