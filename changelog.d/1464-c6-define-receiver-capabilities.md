## 2026-12-28 (round 1464): Check Live Link receiver features separately

**Asked:** Keep the last complete result when an older bridge cannot accept part of an update.

**Added (task 1464, ADR 0211)**
- Group negotiated features by geometry, image, lighting and import support. Check every requested feature before calling the staged update and respect PNG-only pairing.

**Checked:** Four C++ cases await the shared Windows and Linux runs. No mesh operator changed.

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `link127::report`, `apply_if_supported` (`core/link_capabilities.h`) | Group receiver features using the current session gate and decline incomplete requests before committing staged data. | Live Link (task 1464, ADR 0211) |
