## 2026-12-26 (round 1331): Prepare a paired room sender for native checks

**Asked:** Give four disposable receiver trials one saved source and a verified pairing code per run.

**Changed (task 1331)**
- Check the local CLI response against the saved identity, revision ledger and process discovery. Retain sender receipts and a verification-only command include for Hub builds.

**Checked:** Offline fixture and process controls and C++ syntax. Native pairing and persistence remain open.

<!-- tools/README.md -->
after: | `ac123/replay.py`
| `artist126/hub/paired/sender/pairbase.py` | Start a disposable paired sender (round 1331) | See [verification build and receipts](artist126/hub/paired/sender/README.md) |
