## 2026-12-26 (round 1348): Live Link two-client stream check

**Asked:** Investigate unequal client streams in the Linux release suite.

**Fixed (task 1348)** The test reads each material and transform pair on both sockets before the next edit can replace a queued message. It checks all five pairs and compares the complete raw lines. Production coalescing is unchanged.

**Checked:** The loopback case also covers disconnect during a mesh send, continued delivery and reconnection. No geometry stress path changed.
