# 0984: Poly Haven catalog and bounded preview decoding

- **Status:** in review
- **Authorization:** Owner reported broken Poly Haven and Openverse previews. Hub assigned Poly Haven catalog and shared preview backend, with separate UI and Commons work.
- **Requirements:** R-04, Q-04, Q-06
- **Decisions:** ADR 0189, ADR 0195 and ADR 0123

## Scope

Request the texture catalog through the [official API](https://polyhaven.com/llms.txt). The [schema](https://api.polyhaven.com/api-docs/swagger.json) supplies thumbnail_url and img_version. The observed CDN links request WebP. Derive an exact PNG variant for the same texture on cdn.polyhaven.com with the image version. No redirects or arbitrary URLs. Show asset names and match categories alongside tags.

Keep the existing user-triggered worker. Decode one image at a time, allow rectangular images, composite transparent pixels over a neutral matte, and preserve aspect ratio in the existing 128-square tile format. Bound downloads, decoded dimensions and in-memory cache. Prefer PNG in both builds. JPEG support uses the optional libjpeg decoder with a size preflight. Retain a tile when its preview is unavailable. Never use previews to authorize or save original assets.

## Verification

- Validate live texture catalog, one file manifest and PNG sample independently of offline tests. Do not commit network captures.
- Add mocked provider tests for canonical URLs, title, pagination and filtering, dimensions, color, alpha, cache identity, retry, invalid input and original inspection. Keep legacy ambientCG and Commons checks.
- Files are src/editor/online_materials.cpp and .h, src/image/image.cpp and .h, src/image/image_libs.cpp, tests/test_online_materials.cpp and the fragment. Hub runs joined native builds, review and runtime checks.

## Provider checks

The live catalog returned 877 texture entries. All 877 matched the expected identifier, thumbnail URL and eight-character version. The Brown Planks 03 PNG variant measured 255 by 256 RGBA pixels. Its chunk checksums, framing and inflated raster size passed independent checks. Its file manifest matched the existing original map URL layout.
