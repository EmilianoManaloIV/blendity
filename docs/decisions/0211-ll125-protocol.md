# 0211: Live Link sessions and explicit feature versions

- **Status:** proposed for integration
- **Date:** 2026-12-22
- **Requirements:** R-05, R-06, R-10, R-11, Q-03 through Q-06

## Context
ADR 0055 defines line framing. The server retains a single client line and can truncate
at 512 bytes (src/core/net_server.cpp). An app name or bridge release cannot tell us
which optional modules are active. ADR 0183 already gates legacy lightmap transfer.

## Decision
Keep blendity-livelink/1, its sender hello and existing client fields. Only the new
operations use the extra top-level string below. The examples show a legacy client,
an extended client, and the sender's targeted announcement.

~~~json
{"t":"client","app":"Unity","bridge":"1.2.4","caps":["skins"]}
{"t":"client","app":"Unity","bridge":"1.2.5","caps":["skins"],"ll125":"1|unity-a|ready|lights=1,materials=1,atlas=1"}
{"t":"ll125","v":1,"peer":"unity-a","scene":"room","session":"s1","ready":true}
~~~

Use one UTF-8 JSON object per line, at most 511 bytes before LF including any final
CR, at most ten container levels, unique decoded keys and no NUL. Emit LF only.
The extension tolerates a final CR but legacy AC2 and VG1 reject it. Drop optional
features to fit or omit the extension. Keep old AC2, VG1, animation and lightmap
checks independent. The four pipe-separated fields are exactly

1. The literal 1.
2. A receiver-selected opaque peer ID. Peer and session tokens use 1–64 ASCII
   letters, digits or characters from '._:-'. Compare all tokens case-sensitively.
3. Either ready or busy. Busy receives a false readiness announcement. Reconnect
   to change the offer or readiness.
4. An empty string or comma-separated name=version pairs. Names use the peer
   alphabet with a 32-byte maximum. Versions are decimal 1–65535 without padding.
   Reject the whole extension for repeated names, even equal versions.
   For example, "1|unity-a|ready|lights=1,lights=2" grants nothing.

Cache the parsed offer by transport connection. Wait for a complete line without
delaying legacy sync. Bind a valid offer to the sender's scene ID (1–128 ASCII
letters, digits, underscore or hyphen per 1064) and a fresh sender session ID.
Replace the binding on scene change, discard on disconnect and never reuse a
session on reconnect. Even identical peer IDs on two connections stay isolated.

Before sending or applying extended data, require the current peer, scene and
session triple and a ready offer for the exact locally implemented name and
version. Check again at asynchronous completion. A missing feature denies that
operation. Report the decision reason and retain the supported fallback. Feature
owners define their keys and payloads. An offer grants no edit or bake permission.

## Consequences
A silent, old, incompatible or malformed peer only gets existing supported flows.
A compact offer fits alongside legacy fields but requires a reconnect to renegotiate.
This avoids changing the first-line reader or broadcasting new traffic to old peers.
Bindings are transient. Persistent ownership and native overrides remain independent.
The contract performs no I/O, scene mutation or background work.
