## 2026-12-22 (round 1076): Incremental bake transfer

**Asked:** Reuse completed colour pages and transfer only changed assignments.

**Added (task 1076, ADR 0183)**
- Compute separate RGB and baked UV keys on completion. Prepare negotiated atlas deltas per peer and keep unconfirmed owners eligible for repair. Preserve directional divisors for fresh bakes.

**Checked:** CPU reference fixture and fragment audit. Joined native and receiver checks pending.

<!-- docs/ARCHITECTURE.md -->
after: | `Link::Impl::lightmaps`, Unity `LiveLinkApplier`
| `LightingData::prepare_link_keys`, `ll125::BakeTransfer` | Legacy colour and UV keys plus per-session atlas page and assignment deltas, confirmed by generation | ADR 0183 | task 1076 |
