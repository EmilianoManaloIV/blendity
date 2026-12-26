## 2026-12-26 (round 1415): Unreal gameplay listener across sync

**Asked:** Observe real Unreal gameplay callbacks during live volume synchronization.

**Fixed (task 1415)** Keep a begun-play probe world and alarm listener across the controls reconnect. Record receiver activation and positive crossings separately from sync callbacks. Keep unsupported modes visible in the gap journal.

**Checked:** CPU tests only. Hub must verify a fresh native build and simultaneous live run.
