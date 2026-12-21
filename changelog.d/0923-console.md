## 2026-12-21 (round 923): Console history on demand

**Asked** Reduce repeated memory use when opening editors after a long session.

**Changed** A new editor reads the last status message and loads older messages when you open the Console log. Clearing the log invalidates old Fix buttons waiting to appear. Repeated warnings in one frame keep the local Fix.

**Checked** After 100,000 extra messages, the first frame with the Console hidden copied one line. Opening the Console restored the full history. The first open takes more work. Windows and Linux editor and interface tests passed.
