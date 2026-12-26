## 2026-12-26 (round 1401): Godot volume probe disconnect

**Asked:** Fix the closed socket read after the sixth controls tick.

**Fixed (task 1401)** Check for a clean close immediately after polling. Reject transport errors and trailing bytes before acknowledging disconnect. Validate each receive count before reading.

**Checked:** Both new CPU source controls failed before the fix and passed afterwards. A fresh native reconnect trial remains with the Hub.
