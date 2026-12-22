# 0203: Negotiated collider snapshots

- **Status:** accepted through the approved Auto Colliders plan, round 0935
- **Date:** 2026-12-21
- **Requirements:** R-01, Q-01, Q-03, Q-04

## Context

ADR 0196 protects openings and scopes generated parts to one owner. The first-line hello in src/core/net_server.h permits capability negotiation but drops further client replies. A legacy parts reader could ignore a trigger or treat a hull as the render mesh.

## Decision

Retain ADR 0055 framing and the current single and cc1 messages. Use a separate colliderSet record only after a compatible client offer. Each event replaces or retires a whole owner and carries a decimal sequence scoped to the stream. The sender validates resolved ADR 0202 parts before reflecting X into glTF metres. Keep positive local IDs as decimal strings. Invert reflection and winding on decode. See task 0935 for the schema, example streams, limits and receiver axes.

On inability to represent a current installed set, retire owned collision and report loss. A cancelled preview emits nothing. Never approximate an opening by a solid. Do not infer receiver success from sending.

## Consequences

Senders need per-client state, explicit reconnect synchronization and local checks of the full model source revision. Receivers must validate before swapping, preserve manual children and reject stale sequences. A metadata-only receiver cannot establish physics parity. A future acknowledgement needs a separate transport decision.
