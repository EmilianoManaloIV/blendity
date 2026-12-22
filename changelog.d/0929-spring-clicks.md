## 2026-12-21 (round 929): Reach the spring chain menu in the Rigging test

**Asked** Repair the four failed Linux checks for changing a chain's kind.

**Changed** The click test scrolls the Rigging panel until the chain control is visible before opening the list. The final selection now also checks that the chain is active. The editor and its spring simulation are unchanged.

**Checked** The Linux reproducer placed the chain below the panel. The corrected test uses wheel input and real clicks for Soft, None, Ear and Hair.
