## 2026-12-22 (round 1001): Exercise a larger collider record

**Asked:** Verify large compounds beyond the old part limit.

**Changed (task 1001, ADR 0196)**
- Use 1,024 columns to exercise the former 32 KiB record boundary.

**Checked:** The original test fit and restored all 640 columns but their compact serialization did not cross the intended boundary.
