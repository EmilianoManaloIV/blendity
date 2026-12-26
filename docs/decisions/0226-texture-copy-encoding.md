# 0226: Texture copy encoding

- **Status:** proposed for 1.2.6, tasks 1166, 1167 and 1171
- **Related:** ADR 0123

## Decision

Accept immutable straight RGBA bitmaps after image policy and resizing. Return owned bytes or an actionable error. Reuse the existing JPEG and PNG writers and optional OpenEXR library. Keep data PNGs free of display profiles. Require explicit support for ZIP FLOAT on linear copies. Transport checks the active session separately at dispatch and delivery.

## Consequences

A bounded process-local cache compares settings and exact pixel storage. A hash alone could return the wrong asset. Keep file paths and persistence outside the converter. Large conversions may skip reuse. Changes to a destination that leave the resolved conversion identical can reuse bytes after a fresh policy check. No project migration or new library is required.
