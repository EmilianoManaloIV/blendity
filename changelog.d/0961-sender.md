## 2026-12-21 (round 961): Live Link collider updates by owner

**Asked:** Keep linked collision current through edits, reconnects and removals.

**Changed (task 0961, ADR 0203)**
- Each compatible connection receives complete replacements for changed owners. Unsupported and stale sets clear linked collision. Moving sets clear until mass, inertia and receiver body binding can be verified. Older receivers keep singles and compatible cc1 messages.
- The Console names the owner and client and labels queued sends unconfirmed. Receiver application requires separate evidence.

**Checked:** Static checks of producer contracts, stream examples and send order. Native sender, socket and engine runs await Hub verification.

<!-- docs/ARCHITECTURE.md -->
after: | `collider_message`, `lod_message`
| `ColliderSender` and `collider_snapshot` | Per-connection Live Link collider sequences, replacements and retirement | Engine bridge collision | task 0961, ADR 0203 |
