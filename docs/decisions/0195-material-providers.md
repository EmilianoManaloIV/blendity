# 0195: Bounded native material and image providers

- **Status:** approved for the assigned scope
- **Date:** 2026-12-20
- **Requirements:** R-04

## Context
A license reported by an index may differ from the original. A size label alone cannot promise both dimensions or a safe memory footprint. ADR 0189 already isolates ambientCG on a worker.

## Decision
Keep explicit requests, system HTTPS curl with an identifying user agent, fixed origins, bounded responses, local generated filenames, exclusive writes and offline artifacts. No retries or background update requests. Only start a new provider operation by user action. Refuse a changed selection before publication. Retain source and license links, transfer provenance, actual PNG dimensions and local hashes.

- Keep [ambientCG v3](https://docs.ambientcg.com/api/v3/assets/) and its [CC0 terms](https://docs.ambientcg.com/license/). Only its validated package redirect is admitted.
- Display Poly Haven credit as required by [its API](https://polyhaven.com/our-api). Filter its texture catalog locally and inspect individual file manifests before downloading. Reconstruct exact approved PNG URLs for diffuse, OpenGL normals, roughness and optional metalness.
- Follow [Openverse terms](https://docs.openverse.org/terms_of_service.html). Discover only Wikimedia PNG images indexed as CC0. Require independently matching [Commons imageinfo](https://www.mediawiki.org/wiki/API:Imageinfo) and explicit [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) before saving an image. Keep uncertain results link-only. Do not create a PBR material from a standalone image.

Use native rasters only. Preserve sRGB color and linear data semantics. Budget one decode at a time plus compressed inputs. Reject unknown large allocations. Do not promise an 8K variant solely because its compressed transfer is small.

## Consequences
New hosts or variants require explicit support. Unsupported media remain unavailable. The chosen providers see requests and IP addresses. No account, bundled data, new dependency, executable asset or provider-supplied project path is needed. Service terms and the original evidence must be rechecked if the APIs change.
