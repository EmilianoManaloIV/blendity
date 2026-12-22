# 0194: Model interchange conventions and evidence

- **Status:** accepted through the approved 0867 plan
- **Date:** 2026-12-20
- **Requirements:** R-06

## Context
A model format can split a vertex on a UV seam, triangulate a polygon or flatten a parent while preserving its visible surface. Opposite mistakes in a writer and its reader can also cancel out. Compare to a known input and inspect the file convention independently.

## Decision
Use metres, positive Y up and Blendity's left-handed scene coordinates internally. At scale one the [writer](../../src/scene/export.h) mirrors X and reverses winding for right-handed Y-up data. For Z up it additionally maps (x,y,z) to (x,-z,y). FBX and glTF use Y up. A metre in FBX is declared as 100 centimetres. Text USD declares upAxis and metersPerUnit. OBJ lacks standard axis metadata. Accept the Blendity writer's explicit first-line convention and preserve the existing default for untagged files.

Use distinct signed coordinates. Compare world positions at absolute tolerance 0.0001 m for the small fixture, UVs within 0.0001, unit normal directions by dot product at least 0.9999, and weights within 0.0001. Compare name and slot identities exactly for supported simple names. Sample animation at declared times with timing tolerance 0.001 s and translation tolerance 0.0001 m. Compare by corner or sample rather than requiring the same vertex order or count. Record unsupported channels explicitly.

Keep a separate result for each reader, configuration and target. A self-test is evidence only for the local pair. An external application claim requires opening the artifact in that application and checking the same measurements with declared import settings.

## Consequences
Document known losses before export. Do not reconstruct unavailable rigs, hierarchies or material graphs. Fix incorrect conversions once at their owning boundary. See [task 0867](../tasks/0867-model-interchange.md).
