## 2026-12-26 (round 1420): Identify the original Unity mesh recovery blocker

**Asked:** Investigate the shader, gizmo and package findings in both private mesh trials.

**Fixed (task 1420)**
- Check built-in resource identity and loaded dependencies, and verify the shipped uGUI EventSystem script separately. Record the actual rejection before replay in the disposable probe.

**Checked:** Offline paired and storage controls and both Unity reference builds passed. Native recovery and restart need a fresh trial.
