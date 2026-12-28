# 1304: Wait for the active Godot session before taking a room snapshot

- **Status:** integration
- **Authorization:** 097 native room trials
- **Requirements:** Every capture requires an active session, peer and scene from the current connection.
- **Decisions:** Keep the offline verifier strict. Reset the quiet period during negotiation.
- **Implementation:** Hub
- **PR:** Pending

The first live reconnect captured before a binding existed. Repeat on a clean trial and retain rejection of unbound captures.
