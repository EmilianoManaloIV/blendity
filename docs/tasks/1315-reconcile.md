# 1315 Paired recovery transactions

Approved artist 1.2.6 items 033–040, ADRs 0211, 0212, 0215. Sender only.

## Acceptance
- Extend paired recovery inventory with project retention and version. Receive bounded catalog126 v1 native receipts and explicit events via the existing session. Require exact current scope, revision, destination, unique live owner and native confirmation. Never interpret paths or treat a remote receipt as local filesystem authority.
- Show native status and separate two-way confirmation for the selected source. Keep source by default. Invalidate on changes. Use ordinary Undo and refuse implicit subtree deletion. Restore via the existing snapshot route.
- Persist explicit paired source deletes and history transitions with revision storage, replay current scoped operations on reconnect. Never generate deletion from a diff, preview, or partial inventory. Preserve legacy mode.
- Scope src/editor editor, livelink, livelink_window, ll125 session and artist126 sender/revision/recovery helpers, tests/artist126/reconcile and fragment. Focused C++ checks for malformed/stale/mismatched input, policy, history and reopen. Syntax check touched units. Hub owns joined UI, native transaction, engine and interruption verification.
