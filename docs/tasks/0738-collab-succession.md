# 0738: Recover hosting through trusted successors

- **Status:** in review
- **Authorization:** owner instructed implementation of the approved hosting, permissions, succession and Scrum plan after confirming join and access preferences.
- **Requirements:** R-01, Q-05, Q-06
- **Decisions:** ADR 0168
- **Implementation:** Named implementer, test engineer and reviewer in sequence.
- **PR:** pending joined verification.

## Goal
Continue hosting after host loss when the eligible voting devices can form a majority.

## Scope
Ranked trusted full-replica successors, durable election and commit state, planned transfer, and client authority fencing. Control logs, role grants and project heads commit by majority when succession is configured.

## Likely files
Own new `src/core/collab_succession*` modules and focused tests. The Hub owns existing peer, worker, shared protocol, editor and guide files.

## Acceptance criteria
1. Two connected voters can hand off deliberately. Abrupt loss with only two voters preserves offline work.
2. Three voters withstand one loss, prioritize the current highest available successor, and reject commits by a minority, a stale leader or a stale candidate.
3. Restart never votes twice in one term. Membership changes preserve quorum intersection. New leader exposes all admin functions and does not disclose protected data to ordinary guests.

## Voter-channel integration

The Hub assigned the transport-independent adapter on 2026-12-13. A dedicated codec binds messages to the session and immutable roster. Only authenticated pinned voter connections may exchange election, replication and full-snapshot data. Drive heartbeats, timed election with ranked fallback, and planned transfer from the project worker. A trusted snapshot identifies a durable complete project history and its administration state. A client operation succeeds only after its unique proposal is majority committed. Validate restored snapshot data before exposing state. Keep the ordinary peer and editor paths with the Hub.

Exercise automatic recovery after isolating the host in a three-voter in-memory network, including a reachable higher-ranked stale voter. Exercise two-voter transfer over encoded messages, minority fencing, missing history, foreign bindings, duplicate replies, and unique-operation completion. Fail closed on unsupported or oversized input.

The public worker interface is `src/core/collab_succession_channel.h`. Use a private `SuccessionSnapshots` archive per voter. Provision the same project ID, root revision, genesis manifest digest and ordered voter IDs on every device. Stage the project head, opaque full administration state and ordered nominees. The archive verifies each reachable revision and its parents through the project root. The current format admits at most 16 MiB of full encoded history, 16,384 revisions and 1 MiB of administration data. A rejected bundle leaves the receiving project's head untouched.

Drive `SuccessionChannel::tick` with monotonic milliseconds and live pinned voter identities. Route received bytes with the authenticated sender from the association. Queue outbound bytes until the callback returns. To change state, stage the complete candidate, submit a fresh operation digest, retain its receipt and acknowledge the client after `committed(receipt)`. To serve a fresh authoritative read, call `begin_read` with a fresh operation ID and complete through `finish_read`. Local committed data is available for recovery through `read_committed`; `SuccessionSnapshots::restore` imports its verified history into a Store without moving its head. The Hub applies committed project and admin state together and enforces guest visibility. Each log holds at most 65,536 entries. Live changes to the voting roster and automatic log compaction are unavailable.
When a non-nominated but trusted voting replica has the only up-to-date log and the eligible survivor is behind, permit majority-elected replication-only recovery. The recovery coordinator can transfer the existing log and full snapshots to a nominee and hand off through a fresh election. It cannot publish a user edit or serve administration. Test host loss immediately after a voting-only replica supplied the majority acknowledgement.

## Dedicated voter associations

On 2026-12-13 the Hub assigned the live transport bridge. Each link owns a dedicated `PeerTransport` and exchanges independently authenticated offer and answer digests supplied by the caller. Before passing voter-channel frames, verify both devices' Ed25519 proofs against roster-pinned public-key hashes. Bind the signed transcript to distinct protocol/role labels, both voter identities, both ordered SDP digests, project and configuration binding. Use `collab_identity.h` and its provider's portable library. Keep ordinary guest associations outside this route. Bound private frame fragmentation, reassembly and backpressure to accommodate full archive bundles over 64 KiB reliable transport messages. Expose typed readiness, disconnect and application-frame events. The Hub owns roster/signaling UI, seed custody and worker wiring. Verify mutual admission, mismatched pins or transcripts, premature payloads, multi-fragment transfer, and real SDK loopback where available.

In the same candidate, prevent a stranding nomination change by durably preparing an eligible successor before other voters see that entry, and ensure a failed or quorum-ineligible device cannot suppress a connected majority. Retain the previous regressions and test the new failure schedules.

The worker constructs one `VoterLink` per voter pair from `src/core/collab_succession_link.h`. Use the exact same ordered voter list as the coordinator, `channel.binding()`, the project ID, and a provisioned SHA-256 pin for each raw 32-byte Ed25519 public key. The signing callback uses the local private seed. On the offering side call `host`, collect `local_invite()`, then call `approve_answer` with the independently approved answer digest. On the answering side call `join` with the independently approved offer digest and return `local_invite()`. Poll both sides. Add an ID to the channel's connected set on `ready`, call `channel.receive(event.peer, event.bytes, now)` for each `frame`, and remove the ID on `disconnected`. Queue channel sends on the worker. Retain a frame on `busy` and retry it after polling. A new association uses a new link instance. The identity implementation and Monocypher sources come from the 0736 identity provider on the joined revision.

## Editor worker adapter

On 2026-12-13 the Hub assigned `src/editor/collab_authority_session.{h,cpp}` and a focused test. This serial worker adapter owns voter links, bounded send queues, the coordinator and a private project staging store. Persist and reopen the exact enrollment including public-key pins and genesis digest. Local signing keys stay with the desktop. Expose host provisioning, backup enrollment over an independently authenticated private handoff, and dedicated offer/answer exchange. Ordinary seats do not open the actor. For project edits accept `PeerProject::CommitGate`'s prospective revision, validate its committed parent and content identity, and stage without changing the canonical HEAD. For administration changes stage complete admin bytes and nominations against the activated head. Return success for staging only. Deliver project/admin activation as a single confirmed snapshot, fence activation to the current authority, and permit host actions only after the worker confirms both were applied. An enrolled backup may apply a distinct read-only replica event verified against its locally durable committed digest. Installing that event preserves follower status. Loss of host authority or explicit shutdown abandons pending UI work and closes or removes voter links. Test an actual majority publish and the former host's inability to publish after loss. Before admitting an ordinary guest, issue a one-shot fresh-read ticket against the applied snapshot and consume it only if head, administration, snapshot and authority term still match. The Hub owns Worker and PeerProject wiring and the end-user desktop workflow.

### Desktop enrollment and publication

1. On the original host, choose a shared project with a known root revision. Approve the backup devices and independently exchange the public-key hashes of their signing identities. Build an `AuthorityRoster` containing the project ID, root, session, ordered voter IDs and verified pins. `provision_host` stages the full project and administration snapshot in a new private directory and returns its genesis digest and bundle.
2. Distribute the full bundle privately to approved backup holders. Verify its digest and the roster independently on each device, then call `provision_backup` with that device's own signing identity. `export_genesis` lets the original device repeat a failed file export after `reopen`. Guests who have ordinary viewer or editor access use the filtered guest channel.
3. On subsequent launches use `configured(private_root)` before enabling legacy hosting. Reopen enrolled state with the same local signing device. Surface an enrollment error if reopen fails. Exchange offers and answers on dedicated links between voter pairs. Pass monotonic time to `tick` on the project worker.
4. Install `stage_revision` as the worker's deferred commit gate. Supply complete administrative bytes and nominations to `stage_administration`. On an activation event, restore ancestry, install the verified administration data and activate the exact head on that same serial worker turn, then acknowledge through `applied`. On authority loss remove host controls and call `abandon_deferred`. For a new guest, wait for and consume a fresh approved admission ticket before attaching filtered project data.

## Tests and checks to run
Regression for the joined worker fixture at `36f50dd8`: pair the two enrolled backups first and wait for their unique quorum-elected host before connecting the provisioner. Verify all three workers report two authenticated voter links and exactly one applied host. Publish through that host and confirm all three replicas have applied the note before removing precisely the elected host. Require exactly one host among the two survivors and verify the inherited head, settings, majority publication and filtered guest admission through it. The clock-driven coordinator cases cover preference order and ranked fallback. Report the three workers' states when setup stalls.

Run focused collaboration tests through built Windows and Linux executables, joined editor and relevant stress checks, and Windows/Linux/macOS CI on the cumulative head. Use isolated scratch replicas and coordinate build leases through the Hub.

## Risks and edge cases
Account for disconnects, restart and queued edits, conflicting offline changes, stale capabilities and dependency-free builds. Preserve local drafts. Record physical-network checks separately from loopback proof.

## Documentation to update
Update the collaboration guide and `changelog.d/0738-collab-succession.md` with required shared-doc fragment sections. Add a Learn walkthrough where user-facing controls are introduced.

## Outcome

The pre-actor coordinator and dedicated bridge were independently approved at local commit `e45c2447` and passed 1,332 focused checks on both Windows and WSL Linux. The voter configuration is pinned for the session. Committed manifests can change which provisioned voters are nominated and their priority. Replication-only recovery can restore a stale nominee without granting the recovery device public host authority.

The reviewer approved `AuthoritySession` (source blob `e7a33cd4`) for worker integration. Windows and WSL Linux each passed 1,485 checks in 27 focused cases. The signed two- and three-device loopback tests exercise actual `PeerTransport` associations, private durable stores, project ancestry, exact administration bytes, role transfer and minority fencing. The actor suite also verifies retryable malformed enrollment, extended Windows paths, stale-writer teardown and direct reopen as a follower. The stale-writer test uses two actor instances in one process. Separate process-termination probes on Windows and Linux recovered the last acknowledged vote and denied a second candidate.

The exact SDK build/run records are in the assigned worktree under `build/0738-focus/final-win.log` and `final-wsl.log`. The Windows build without the RTC SDK passed 1,355 focused checks (`no-rtc.log`).

The Hub's joined fixture creates three independent editor workers and pairs all three signed native voter links. One backup takes over after shutting down the original host worker, inherits the six-seat setting, admits a new guest using fresh quorum approval, and publishes a note to the remaining backup. The test checks that the ordinary guest receives a filtered copy. Windows and WSL Linux passed this fixture within their 3,097-check joined collaboration runs with the final actor storage-recovery fix. A separate Hub reviewer approved the joined authority gates. Physical network and hosted CI results are separate from these local tests.

Trusted rooms retain divergent offline edits as drafts. Full private rooms can use the existing conflict resolver. Reconciliation into the trusted majority history remains an acceptance gap.

On PR #538 at `36f50dd8`, hosted macOS reported only the failed `first_host` assertion after 11.82 seconds. The original fixture required the provisioner to win. Rank preference expires and the fixture did not record which voter held authority. The revised Windows loopback fixture elected a host from the backup-only quorum and passed 38 checks with the final selector `a surviving voter takes over`. The focused controls passed 49 minority-fencing checks, 56 transfer checks and 32 three-device recovery checks. Hosted macOS verification of the revision remains pending.

## 1.2.0 release regression â€” trusted voter progress

Authorization is the owner's instruction to repair the release checks for #544 before 1.2.1. Continue ADR 0168 without changing the wire format, trust model, voting or timeout thresholds. Hosted macOS failed the backup election on #544 and publication on #545. Both are real asynchronous checks. Neither log identifies the transport cause.

Scope includes src/editor/collab_authority_session.cpp, a private queue helper, src/core/collab_succession_link.cpp and its header, tests/test_collab_authority_session.cpp and tests/test_collab_worker.cpp. Preserve a queued heartbeat's turn on replacement under load. Send available data and consumption acknowledgments without waiting for another idle poll. Observe authenticated peer counts before election and retain the full takeover, note, admission and privacy checks. Reject stale or malformed traffic as before. Never acknowledge an unconsumed frame.

Verify a one-frame-per-heartbeat backlog, replacement byte limits, fresh authenticated links, transfer, replica delivery and failover. Run Windows full and reduced builds, Linux, independent review and hosted macOS. Report what remains unverified and document in the 0834 Network fragment.

The macOS jobs [156074488765](https://github.com/EmilianoManaloIV/blendity/actions/runs/50573155606/job/156074488765) and [156076892487](https://github.com/EmilianoManaloIV/blendity/actions/runs/50580855225/job/156076892487) failed at election and replication respectively. With one send available per heartbeat, replacing status and append frames by moving them to the back can send status each time. Replacement now preserves position, and sending a frame or consuming one can transmit immediately. The worker test separately observes authentication on both ends. No election, trust or timeout constants changed.

Independent review approved the queue and transport changes. Two deterministic tests cover slow delivery, coalescing and shared byte accounting. On the 1.2.0 candidate the Windows full and reduced collaboration suites passed 3,214 and 2,563 checks. The respective editor groups passed 5,161 and 5,140 checks. Linux passed 2,563 collaboration and 5,159 editor checks. Six fresh Windows worker repetitions completed with 39 checks each and process exit zero. An earlier separate invocation printed the passing case without the final count, so it was excluded. Hosted macOS remains the external confirmation. The logs alone do not establish whether the queue issue caused each remote failure.
