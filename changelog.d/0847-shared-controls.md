## 2026-12-20 (round 847): Stable labels and keyboard explanations

**Asked:** Help artists identify an unavailable command without changing the layout.

**Changed (task 0847, ADR 0191)**
- Buttons keep the same caption and icon layout when disabled. If a label is shortened, keyboard focus reveals its full name alongside the reason.
- Long captions now take a single forward scan to find the last character that fits before the ellipsis.

**Checked:** See task 0847 for the input and interface checks.

<!-- docs/USABILITY.md -->
after: Preferences keeps the field being edited visible
When space is tight, a button keeps its label ahead of its icon. Tab to a shortened button to read its full name and, when unavailable, the reason.
