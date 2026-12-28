## 2026-12-27 (round 1442): Keep volume probe ticks readable during replacement

**Asked** Prevent a disappearing tick marker from interrupting Unreal controls.

**Fixed (task 1442)** The disposable sender closes and replaces each marker in place. Windows sharing conflicts have a bounded retry. Unreal reads once per poll, defers unavailable ticks and rejects malformed or skipped values.

**Checked** Isolated Windows CPU tests covered concurrent polling, locked destinations, write failures and strict progression. A fresh matched four-editor trial is still required.
