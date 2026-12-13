## 2026-12-13 (round 736): Join a shared session with a private link

**Asked:** Make peer joining simpler and let the host control participant capacity.

**Changed (task 0736, ADR 0168)**

- Add one-time private LAN links and a host-set participant limit. Authenticate the connection before attaching project replication.

**Checked:** See the task for platform builds, test evidence and outstanding acceptance gates.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
Shared projects support private join links and a host-set participant limit.

<!-- docs/USABILITY.md -->
after: | Getting a scene into Blender or Unity meant exporting
| Joining a LAN collaboration required forwarding offers, answers and digests. | The host can copy a private join link and choose the participant limit (round 736). |

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `collab::HostAdmission` | One-time invite verification and host capacity before canonical project replication | ADR 0168 |
