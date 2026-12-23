## 2026-12-22 (round 1065): Live Link bake payload contract

**Asked:** Keep HDR lighting, direct inclusion and exact surface placement verifiable across receivers.

**Added (task 1065, ADR 0213)**
- A C++17 page and binding codec validates optional direction and shadowmask planes, dimensions and placement before replacing decoded data. Existing peers are unchanged.

**Checked:** Python reference bytes, mirrored UVs, direct and indirect keys and truncated records. Native ll125_1065, joined integration and stress await Hub slots.

<!-- docs/ARCHITECTURE.md -->
append:
## Live Link bake payloads

ADR 0213 separates immutable BAP1 lightmap pages from BAB1 owner bindings. Match the current manifest and page hash before committing an assignment.
