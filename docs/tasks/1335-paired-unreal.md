# 1335: Verify paired Unreal room recovery

- **Status:** in review
- **Authorization:** Hub 1.2.6 assignment 1335 for 033–040 and 097
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0055 and 0086, existing receiver guards
- **Implementation:** pairunreal with independent testing then review
- **PR:** pending Hub integration

## Goal

Exercise the actual editor receiver and saved catalog with the 1331 protected room sender.

## Scope

Disposable copied Lobby only. No product changes, builds, native runs or external publication here.

## Likely files

tools/artist126/hub/paired/unreal, tests/artist126/pairunreal and changelog.d/1335-paired-unreal.md.

## Acceptance criteria

1. Stage only a fresh isolated project. Require run-specific local approval before removing any transient fixture actor. Disable discovery and expiry.
2. Check committed inventory and ready against sender scope. Remove a generated mesh actor and Restore through real reconnect. Check sibling references and a local edit during resolution.
3. Exercise protected refusal, local two-way double confirmation and cancel with captured output isolated from transport. Unlink and verify durable state and catalog on cold reopen. Inject an interrupted catalog transaction and verify original bytes.
4. Reject stale, partial, mismatched or modified evidence. Document Hub stage, build, run and verify.

## Tests and checks to run

Offline Python staging and negative evidence checks. Fragment and whitespace checks. Hub owns native verification.

## Risks and edge cases

Pairbase v1 supports protect only. Local two-way simulation cannot demonstrate source authorization. No expiry, process crash or baked asset coverage.

## Documentation to update

Trial README and round fragment.

## Outcome

Six offline tests passed with real staging and synthetic sender/editor evidence (py -B -m unittest discover -s tests/artist126/pairunreal -v). The test worker identified a Windows profile path collision, fixed with separate prefs-live and prefs-cold folders. Native acceptance remains with Hub.
