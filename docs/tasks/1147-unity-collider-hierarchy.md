# 1147 Group linked Unity collision by owner

Owner selected one Colliders child per source object with individual shapes beneath it. Retain primitive transforms, generated IDs, layers, flags, triggers and mesh references. Use a serialized root reference on the linked owner, never claim a manual object by name. Legacy flat children must retire on refresh. Preserve manual additions and isolate neighboring owners. Cover removal, repeated snapshots, unsupported scale, volume invalidation and a real Blockout transfer in Unity 2022.3. No project physics changes.

Scope covers Unity Live Link receiver, tests and docs. Verify from fresh packages before updating the installed preview and the open project's bridge. The existing scene remains unsaved.
