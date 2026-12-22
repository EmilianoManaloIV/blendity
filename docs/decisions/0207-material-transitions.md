# 0207 Blockout material transitions are shading data

## Decision

Derive a read-only contact table in the Blockout worker after slot and UV assignment (ADR 0129). Only welded edges with different slots can contribute. The larger width wins unless a face explicitly chooses zero. The width measures the distance from the contact on each side in Blockout space. Sample both opaque standard materials before lighting, projecting into the adjacent UV chart. Choose the strongest influence where bands meet.

Use the existing CPU fallback for views and native path tracing with active transitions. Material selection, positions, topology, normals, physics, IDs and source assets stay unchanged. An ordinary mesh edit drops the table. A live rebuild recreates it from authored settings.

## Consequences

Smooth contacts can cost more than hard joins. Sharp by default avoids contact setup and keeps GPU eligibility. Solid mode, external renderers, mesh export and baked mesh files retain discrete slots. The transient table requires no scene format extension. Do not use a geometric fillet for a material change or multiply vertex tints across an entire large wall.
