## 2026-12-26 (round 1199): Send Light Probe Groups over Live Link

**Asked:** Transfer probe group membership, individual positions, settings and compatible baked samples.

**Changed (task 1199, ADR 0119)**

- Encode the group's ordered world positions, enabled state and Remove Ringing settings for a negotiated receiver.
- Use a complete replacement for changed membership. An empty group clears its members and a retired component has its own message.
- Require a matching bake scene key, world positions and finite L2 coefficients before attaching samples. Missing or stale samples leave placement available for a destination bake.

**Checked:** Focused checks exercise the body for a moved or deleted probe, empty membership, retirement and stale or invalid samples. Joined transport and receiver checks are pending.

<!-- README -->
after: Unity Live Link applies completed Blendity lightmaps
Unity Live Link can receive authored Light Probe Group positions and compatible L2 samples (round 1199).

<!-- docs/USABILITY.md -->
after: | A bright lamp left a dark ring and a light spot behind a probe-lit object
| Light Probe Groups need to follow probe edits in a linked scene. (round 1199) | Send complete membership after moving or deleting a probe. Where compatible baked samples are unavailable, use the destination's lighting policy to request a bake. |

<!-- docs/ARCHITECTURE.md -->
after: | `LightProbeGroupComponent`, `probe_volume_from_points`
| `light_probe_group_body` (`editor/artist126/probes/a126_probes_1199.cpp`) | Round 1199 encodes ordered world placement and Remove Ringing settings. A matching native bake contributes raw coefficient-major RGB L2 rows. | Light Probe Groups over Live Link lights=1, probes=1 and lighting126=1 |
