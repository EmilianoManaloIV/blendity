## 2026-12-25 (round 1299): Windows saves artist settings again

**Asked:** Fix rejected settings in the Windows native settings, quality and recovery tests.

**Fixed (task 1299, ADR 0223)**
- Store each list of choices inline so Windows accepts valid options such as project deletion policy and lighting overrides. Reject empty or unknown options without changing an existing selection.

**Checked:** Optimized Windows CPU tests passed all 340 settings, 96 quality policy and 103 recoverywire checks. The separate scene case awaits the joined build. Geometry stress does not apply.
