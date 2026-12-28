## 2026-12-25 (round 1326): Unity offline API version checks

**Asked:** Resolve the false GetInstanceID compile failure on Unity 6000.6.

**Fixed (task 1326)**
- The three offline checks now select the receiver's GetEntityId branch from Unity 6000.5 onwards.

**Checked:** Four version cases, 32 import policy cases, all three diagnostics on 2022.3.22f1 and 6000.6.7f1, export rollback and retry. An injected compiler error failed 1095 as expected.
