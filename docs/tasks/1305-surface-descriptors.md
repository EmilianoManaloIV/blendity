# 1305 Send Godot descriptors only for emitted surfaces

Status: in review
Follow-up to 1288 and Godot 1296 under approved 1.2.6 sender work. ADRs 0055, 0211 and 0212.

## Problem
The room trial sends owner 20 slot 5 twice even though it has no primitive. A renderer can retain unused source slots while the exported GLB contains only occupied surfaces. A descriptor for an absent surface cannot be applied.

## Scope
Change src/editor/livelink.cpp, sender helpers in src/editor/artist126/syncsender and the ll125 editor session material dispatch. Extend tests/artist126/syncsender and add changelog.d/1305-surface-descriptors.md. No receiver, exporter or wire changes.

## Acceptance
- Keep all legacy material keys, textures and ordered object slot arrays including holes. Gate Godot surface descriptors on source slots from the exact base GLB queued for that owner and client. Preserve other receivers' key-based descriptors and existing ownership and override checks.
- Omit unused trailing and interior slots without compacting indexes. Reject missing or ambiguous mapping. Previews and LODs cannot redefine the base layout. A blocked negotiated final cannot publish its layout early.
- Retry a returning or remapped surface even for an unchanged material hash and topology. Godot clears its managed descriptors on every base mesh replacement. Refresh all occupied slots per replacement and suppress duplicate polls between replacements. Isolate owners and peers and retire stale routing on disconnect, removal and stop.
- Cover six-slot room, removal and return, sparse remap, unchanged bindings and isolation with focused CPU tests. Independent review before one local commit. Hub owns live trial and native override verification. No engines or broad builds.
