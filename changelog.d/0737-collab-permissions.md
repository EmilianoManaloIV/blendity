## 2026-12-13 (round 737): Filter collaboration replicas by participant

**Asked:** Let the host control which shared folders and scene objects a participant can view, read or change.

**Changed (task 0737, ADR 0168)**

- Resolve role and named rules against the host's folder and object hierarchies. Check each affected resource before accepting an edit. Changing a rule or a participant's role invalidates earlier access sessions.
- Generate a separate revision history for each restricted connection. Rebuild visible scene objects and renderable surfaces from admitted scene data. Withhold opaque scenes, unclassified files, authoring layers and geometry shared with a Hidden object.
- Advertise eligible in-place transforms to each participant. Recheck the current display revision, authoritative parent chain and rights on all descendants before returning a transform edit for the host to publish.

**Checked:** All 444 focused checks across 12 cases passed on Windows and Linux, including decoding filtered geometry, scanning revision bytes, withholding old mesh history after its ownership changes, and publishing an authorized batch through the project store and reopening it. Task 0737 records joined verification separately.

<!-- README -->
after: Invited peers can edit shared scenes and notes with recoverable local revisions.
Participant-specific replicas can withhold hidden objects and shared geometry.

<!-- docs/USABILITY.md -->
after: | Collaborators needed to exchange complete scene files by hand.
| Sharing a project could disclose private scene objects through its revision history. | A filtered replica starts with the participant's visible scene and serves its own history (round 737). |

<!-- docs/ARCHITECTURE.md -->
after: | `collab::PeerProject` and `EditorCollaboration`
| `collab::AccessPolicy` and `collab::ReplicaProjection` | Resolve authenticated resource access, regenerate a permitted snapshot and look up revisions within one participant's current stream | ADR 0168 |
