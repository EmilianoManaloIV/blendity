# ADR 0215 — Live Link material channels v1

Accepted for round 1067. Related decisions include [Live Link](0055-live-link.md) and [Blockout transitions](0207-material-transitions.md).

## Decision

Use a fixed set of named slots. A texture can supply several slots, with sampling and colour interpretation per binding. Cache keys for decoded textures must distinguish colour and data views. Preserve straight RGBA8 bytes until decode. Filter colours in linear space. The CPU reference decodes one texel per slot before shading.

| Index | Slot | Interpretation | Fallback RGBA8 or R |
| --- | --- | --- | --- |
| 0 | BaseColor | sRGB RGB and linear A | 255,255,255,255 |
| 1 | Emission | sRGB RGB times nonnegative linear emission_strength (default 1) | 0,0,0,255 |
| 2 | DetailColor | sRGB RGB | 255,255,255,255 |
| 3, 4 | Normal, DetailNormal | linear tangent RGB | 128,128,255,255 |
| 5 | Metallic | linear metal fraction | 0 |
| 6 | Roughness | linear roughness, smoothness is one minus this value | 128 |
| 7 | Occlusion | linear, white unoccluded | 255 |
| 8 | Opacity | linear coverage multiplier | 255 |
| 9 | DetailMask | linear detail weight | 0 |
| 10 | Height | linear normalized height | 128 |
| 11, 12 | SeamA, SeamB | independent linear masks on the two sides of a contact | 0 |

Extraction supplies constants or sampled texels for every slot. Apply fallback values when no authored value exists. Zero-initialized pixel storage represents black transparent data. The channel index is fixed within v1. Scalars select RGBA component 0 through 3, default R. Other slots require component 0. Only slots 0 through 2 set srgb. Alpha on slots other than BaseColor is ignored unless explicitly bound as a scalar. Divide bytes by 255. Decode sRGB using the image module. For normals map RGB to [-1,1], negate Y once if flip_green indicates a negative-green source, then normalize. Canonical +Y points along the positive UV bitangent. Adjust tangent handedness consistently with destination basis changes.

Select UV set 0 (default) or 1 per slot. From a lower-left origin, multiply by signed XY scale (default one), rotate counterclockwise around zero by radians, add XY offset and repeat using fractional parts. Rotation and offset default to zero. Zero scale samples a constant coordinate. Convert image row order at the adapter boundary. Reject missing requested coordinates or report the fallback.

Opaque (0, default) forces alpha one. Mask (1) and Blend (2) use base alpha times Opacity times scalar opacity (default one). Mask keeps equality at cutoff (default 0.5). Blend uses straight alpha and zero coverage is invisible. Disable backface culling for double_sided (default false). Keep the base and detail samples separate for inspection. At full detail weight multiply base by linear detail colour and layer the tangent detail normal. At zero leave base unchanged. Interpolate the colour multiplier from white and the detail normal from flat before normalized tangent-space composition. Displacement in metres equals (Height minus height_midlevel) times signed height_metres, default midpoint 0.5 and scale zero.

For opaque standard contacts in ADR 0207, each side uses its own mask times 0.5 as the adjacent material weight before lighting. Zero keeps a sharp edge. Select the strongest contact at intersections. Never overwrite opacity, detail masks, geometry or IDs. These weights describe sampled shading, independent of contact width generation.

## Validation and compatibility

Require finite parameters, unit-range opacity, cutoff and midpoint and valid enumerations before applying. Validate external integers before narrowing. Reject malformed bindings as a unit and retain the last accepted material. The API leaves prior output intact on failure. Example base (128,64,255,127) decodes to approximately (0.21586,0.05127,1) and fails default Mask with full opacity. Metallic byte 128 remains 128/255. Setting srgb on Metallic invalidates the entire descriptor.

The sender owns framing and asset references. Use only negotiated material extensions. Never serialize C++ memory. Leave legacy peers on their existing path and protect authored destination overrides. Report unsupported mappings and offer an explicit bake where available. This reference defines neither graph extraction nor renderer parity. HDR texture formats, native shader choices, persistence and transformed normal basis reconstruction require separate adapter checks.
