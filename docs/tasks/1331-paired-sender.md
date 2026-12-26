# 1331: Disposable paired room sender

- **Status:** in review
- **Authorization:** Hub assignment 1331 at f0e27e882, approved 1.2.6 brief and HUB.md
- **Requirements:** 033–040 and 097 native verification support
- **Decisions:** none needed
- **Implementation:** assigned pairbase integration worker
- **PR:** Hub after integration

## Goal
Give four native receiver trials the actual saved room identity, pairing code and port of a live, locally opted-in Blendity process.

## Scope
- In scope are a Python context manager, test-only CLI hook for Hub integration if needed, and offline checks.
- Product edits, launches of native software, sockets from this helper, source edits, deletion, receiver authorization, installation and publication are excluded.

## Likely files
- tools/artist126/hub/paired/sender, tests/artist126/pairbase, this spec and fragment.

## Acceptance criteria
1. Create and verify the canonical 1157 room in an exclusive fresh directory outside projects. Isolate project, preferences, trash and cache. Refuse reused roots, invalid budgets and missing or expired timed grants.
2. Use headless commands to open the saved scene, wait, enable identity, start an ephemeral listener and explicitly pair locally. Publish connect.json only for live matching discovery, durable scene token and matching project and branch from the native revision ledger. Refuse legacy fallback.
3. Expose start and check per samples/pairbase.md. Bound sender lifetime, reap only the launched child on error, and publish receipt.json only on successful completion with unchanged fixture, run, sender, scope and hashes.
4. Keep network authority out of the harness. Document receiver evidence and separate native verification gaps.

## Tests and checks to run
- Python offline unittest discovery in tests/artist126/pairbase with real fixture and simulated process boundaries. Check fragment and git diff. No product or geometry change requiring stress.

## Risks and edge cases
At base only draw_recovery calls enable_pairing. Hub must supply a local CLI route before native acceptance. See requests/pairbase.md, samples/reconcile.md, returns/catalogqa.md, tools/artist126/hub/catalog/README.md and src/editor/artist126/revisionwire/a126_revisionwire_provider.cpp. Discovery alone cannot establish pairing.

## Documentation to update
- changelog.d/1331-paired-sender.md and sender README.

## Outcome
Independent test engineer supplied 13 offline tests. Review added a changed connection file regression. All 14 pass after fixing path hashing, requiring every original map hash and checking the saved connection before publication. Clang C++17 syntax check with the verification include in the native command handler passed. Native pairing and receiver persistence await Hub verification.
