# Volume Group receiver checks

Run from the joined repository root with Python 3. Use new paths under a disposable scratch directory. Never connect an owner project. The stream begins a scene sync.

    py -3 -B tools/vg124/receivers/check.py
    py -3 -B tools/vg124/receivers/harness.py generate --out scratch/cases
    py -3 -B tools/vg124/receivers/harness.py package unity --out scratch/unity
    py -3 -B tools/vg124/receivers/harness.py replay unity scratch/cases/lobby.stream --port 17051
    py -3 -B tools/vg124/receivers/harness.py compare scratch/cases/lobby.json scratch/observed.json

check.py generates all cases from 1009, checks their expectations and the native golden message, exercises the real Blender metadata decoder on dictionaries and runs Python tests. Run the registered vg124_1050 group separately for native wire decoding. The .jsonl files contain only vg1 lines for applier tests. The .stream files add hello, sync, identity owners and sync_end. Negative sequences in tests/fixtures/vg124-wire/negative.json use the lobby path. Each stream needs a fresh connection.

Use unity, unreal, godot or blender for both package and replay. The deterministic zip and matching project/ tree are source overlays for fresh projects made by the Hub. Use Packages for Unity, Plugins for Unreal, addons for Godot and the isolated scripts/addons directory for Blender. Enable the bridge in the scratch editor, connect manually to 127.0.0.1 on the selected port, capture before disconnect and close the connection. The server checks the client name and vg offer and exits after disconnect or a five-minute socket timeout. Old peers use old-peer.stream. Delivery alone proves no runtime behavior.

In each game drive the point actor through the matching tests/fixtures/vg124 path in metres, one sample per fixed tick from zero, converting axes once. Observe after the whole stream has applied. Use no local binding for audio profile 42 (requested gain 0.5). Record a JSON object with these arrays.

- owners contains every synced owner ID once in numeric order as decimal strings.
- events contains [tick, actor, group, phase] in tick then numeric group order, with decimal string IDs and Enter or Exit.
- weights contains [actor, group, samples] per active pair in numeric order. Report the normalized group weight before audio binding. Only samples allow 0.01 absolute error.
- actions contains event rows with the local handler key appended. Any action fails the unbound cases.

Negative cases have no active sensors, samples or callbacks. Disabled definitions can retain disabled metadata. Blender is metadata only. Record unsupported channels separately and never synthesize observations. Use 1054 for simultaneous live checks and 1055 for actual build, offline and restart checks. Keep the joined revision, engine versions, input streams, recorded traces and logs alongside each result.
