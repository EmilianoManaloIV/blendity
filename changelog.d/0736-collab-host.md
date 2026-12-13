## 2026-12-13 (round 736): Host and join shared projects

**Asked:** Make peer joining simpler and let the host control participant capacity.

**Changed (task 0736, ADR 0168)**

- Add one-time private links, nearby passcode rooms and a host-set participant limit of two to eight.
- Use HTTPS rendezvous for public internet links. Establish the encrypted peer connection before sharing project data.
- Use signed device identity for named participants and a separate local store for refreshed filtered views.

**Checked:** See the task for platform builds, test evidence and outstanding acceptance gates.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
Shared projects support private join links, nearby passcode rooms, optional HTTPS rendezvous and a host-set participant limit.

<!-- docs/USABILITY.md -->
after: | Getting a scene into Blender or Unity meant exporting
| Joining a LAN collaboration required forwarding offers, answers and digests. | The host can copy a private join link and choose the participant limit (round 736). |

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `collab::HostAdmission` | Invite and passcode verification before project replication | ADR 0168 |
