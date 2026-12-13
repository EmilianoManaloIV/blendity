# 0733: Offline revision storage and merge
- **Status:** in review
- **Authorization:** Owner-approved shared-project plan, Hub assignment 0733 on PR #535 at 8202e426.
- **Requirements:** C-04 and the shared-project plan.
- **Decisions:** ADR 0167 (Hub).
- **Implementation:** Planning task for the storage architecture, then independent test and review.
- **PR:** Hub integration pending.

## Goal
Keep exact project snapshots across restarts and reconcile edits made independently while offline.

## Scope
The local store owns immutable manifests, blobs, ancestry, merge and explicit conflict resolution. The Hub owns integration, build registration and ADR 0167. Other tasks own scene semantics, editor and transport.

## Likely files
- `src/core/collab_store.h` and `.cpp`
- `tests/test_collab_store.cpp`

## Acceptance criteria
1. Separate local stores exchange parent-first revisions, preserve arbitrary bytes and verify canonical SHA-256 identities. Reimport is idempotent.
2. A reopened store exposes a complete head. Interrupted or rejected writes preserve the previous head. Concurrent stale writers cannot overwrite each other.
3. Three-way merge combines independent keys, deletions and disjoint Markdown line edits. Fast-forward, repeated merge and ancestor cases preserve ancestry.
4. Conflicts retain base and both sides, including absent values. Resolution requires an explicit decision per conflict and retains both parents.
5. Reject invalid ids, missing parents, corrupt objects and oversized inputs. Logical keys never become filesystem paths.

6. The Hub-authorized scene reconciler may submit a fully resolved record set. Publish it with two distinct verified parents in local/remote order only while the expected local head is current and normal snapshot limits hold.

## Tests and checks to run
Run focused scratch storage workflows and repository fragment checks. Hub runs joined Windows/Linux editor and CI verification.

## Risks and edge cases
The canonical manifest begins with ASCII BCR1. Big-endian 32-bit counts frame ordered parent IDs, then sorted records (key byte length, key bytes, lowercase 64-byte SHA-256 blob ID). The revision ID hashes that complete manifest. Limits per revision are two parents, 100,000 records, 4,096 bytes per key, a 16 MiB manifest and 256 MiB total value bytes. Keys remain opaque bytes on disk.

The merge engine compares independent keys exactly. Markdown line reconciliation applies to notes/ and docs/ keys with a case-insensitive .md extension. It preserves CRLF and final newline state, and requests explicit resolution when binary content or alignment limits prevent a safe text merge. The limits are 4 MiB and 65,536 lines per input and four million LCS cells per trimmed alignment. For criss-cross histories, distinct tips require a choice on keys for which the best common ancestors disagree. The preview retains the IDs of those ancestors.

Immutable objects are flushed and published before HEAD under an OS-held lock. An interrupted attempt may leave unreachable immutable objects or a temporary file. Retry reuses identical objects and overwrites the temporary. A disk flush error after HEAD replacement requires reopening to learn the visible head.

## Documentation to update
Round changelog fragment with architecture row. Hub owns shared documentation.

## Outcome
MSVC x64 focused runner linked core.cpp, net.cpp, collab_store.cpp and the independent tests_collab_store() suite. Seven cases passed, 134 checks, zero failures. Scratch build and output: %TEMP%/0733-store-check/check.cmd and results.log. The tests force a pre-HEAD publication failure and restart, and exercise exact hashes, two replicas, criss-cross merge bases, explicit choices and corrupted objects. The seventh fixture exercises the scene reconciler, including corrupt parents and stale head rejection. Independent first review found two POSIX directory durability gaps. The revised store flushes each newly created ancestor entry and flushes both immutable-object directories before HEAD publication or import acknowledgment. Physical power-loss behavior was not exercised. The Hub owns joined cross-platform checks.

Independent follow-up review approved tree 4af6b70f526b7ed5129983898379404ec19ddd2a after tracing create_store_root, publish_head, import_revision and reconcile. The reviewer inspected the 134-check MSVC log. Only this review record was added afterward.
