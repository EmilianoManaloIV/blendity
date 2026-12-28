## 2026-12-22 (round 1137): Audit Live Link editor journeys

**Asked** Check keyboard and pointer workflows across narrow docks, themes and scaling settings.

**Changed** A guided audit records connection recovery, comparison, rebake cancellation and conflict resolution through offline reopen. Its checker flags incomplete observations and inconsistent state transitions.

**Verification** Synthetic records exercise the checker. Joined editor recordings require independent inspection.

<!-- tools/README.md -->
after: | `hci_fitts_audit.py` |
| `ll125/usability/journeys.py` | [Live Link keyboard and pointer audit](ll125/usability/README.md) | `python tools/ll125/usability/journeys.py plan` |
