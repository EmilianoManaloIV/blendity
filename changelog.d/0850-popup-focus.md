## 2026-12-20 (round 850): Return to the command that opened a popup

**Asked:** Keep keyboard navigation predictable and explain unavailable choices.

**Changed (task 0850, ADRs 0191 and 0192)**
- Closing a popup opened from a focused button can return keyboard focus to that button. A dialog opened by a menu inherits the return destination.
- A menu choice with an explanation can show it on focus or tap. A press refused while unavailable cannot turn into a selection on release.

**Checked:** See task 0850 for the keyboard and pointer fixtures and pending platform checks.

<!-- docs/USABILITY.md -->
after: Preferences keeps the field being edited visible
A keyboard-opened popup returns focus to its button when it closes. In menus, focus or tap an unavailable choice that offers a reason to read its explanation.
