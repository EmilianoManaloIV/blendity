# 1285: Unreal room acceptance

- **Status:** in review
- **Authorization:** 1.2.6 Hub wiring.json, plan 097
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0055, 0086. Disposable test instrumentation only.
- **Implementation:** roomunreal with sequential independent testing and review
- **PR:** Hub integration pending

## Goal and scope

Run the 1157 Office Ceiling fixture through the 1163 two-sender sequence in one disposable Unreal editor. Restrict changes to tools/artist126/hub/room_unreal and round documents.

## Acceptance criteria

1. Stage a fresh isolated plugin copy and bind product connections to the launched sender. Inspect editor actors, native mesh UV channels, material sections and assigned textures.
2. Require a missing ceiling map, recovery on reconnect and removal of editable stairs without stale helpers or damage to baked room and ramp. Reject absent or ambiguous observations.
3. Document commands, evidence and limitations. Never grant native credit from offline tests.

## Tests and risks

Exercise negative controls and staging without engines, check fragments and diff. Hub reserves native build and live trials. Watch for global discovery, stale files, partial sync and unrelated editor changes.

## Candidate and evidence

The [trial instructions](../../tools/artist126/hub/room_unreal/README.md) cover the isolated UE 5.8 build, run and verification. The staged module observes FBlendityLinkClient::Tick and FBlendityLinkApplier after the production handshake. The launch path reuses tools/artist126/hub/room/smoke.py send. Task 1157 supplies UV0 only.

Windows passed 13 offline controls in tools/artist126/hub/room_unreal and 14 existing controls in tools/artist126/hub/room. The fixture verifier, changelog check and staged whitespace check passed. Independent testing exposed overlapping triangles. Review identified missing attachment and camera checks and recommended material tint readback. The candidate includes those fixes and regression controls. No engine execution or native acceptance. The Hub retains the joined build and witnessed trial.
