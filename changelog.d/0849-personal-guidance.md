## 2026-12-20 (round 849): Personal guidance and spacing

**Asked:** Let people adjust guidance and spacing independently and borrow a layout without replacing their shortcuts and tools.

**Changed (task 0849, ADR 0191)**
- Preferences previews four personal choices across editor windows. Reset Guidance restores only these defaults.
- Load Layout Only takes the main window arrangement from a UI file. Load still imports the full configuration.

**Checked:** Task 0849 describes the editor tests and independent restart and layout checks.

<!-- README -->
after: 4. In Preferences, press **Tab**
   5. Under **Guidance and spacing**, try **Brief tooltips**, **Status hints**, **Viewport labels** and **Roomier rows**. **Reset Guidance** restores just these four defaults.

<!-- docs/USABILITY.md -->
after: Preferences keeps the field being edited visible
In Preferences, adjust tooltips, status hints, the Scene toolbar's projection label and row spacing independently. Brief tips preserve unavailable controls' explanations and shortened button names. To reuse another person's main window arrangement, choose **Load Layout Only** under **UI file**. **Load** can also replace shortcuts and tools.
