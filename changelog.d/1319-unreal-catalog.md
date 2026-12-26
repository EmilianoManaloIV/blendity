## 2026-12-26 (round 1319): Protect paired Unreal mesh copies

**Asked:** Keep linked assets recoverable and confirm reverse deletion separately.

**Changed (task 1319)**
- Record native preview owners, verified material and texture bindings and private mesh descriptions in the paired project. Keep baked packages and shared data outside automatic cleanup.
- Move private mesh copies into Recovery after explicit source removal and complete inventory. Accept a newer source restore. Expire only with local authorization.
- In two-way mode, request deletion for one locally removed preview with separate confirmation in Unreal and Blendity.

**Checked:** Standalone Clang tests passed 61 catalog and 90 receiver checks. Native compilation, live editor and saved scene checks remain with Hub.

<!-- README -->
after: For paired Unreal Live Link, put the saved workspace pairing code alone
With catalog126, Unreal stores private mesh descriptions under Saved/Blendity126 in a 32 MiB catalog with Meshes and Recovery/Meshes sections. Source Undo restores a retired copy on the next complete inventory. To allow permanent expiry on later inventories, put the exact pairing code alone in Saved/BlendityExpire126.txt. Remove that file to stop expiry. The source project sets retention, default seven days. In two-way mode, remove one linked preview and use **Request source deletion** twice, then confirm separately in Blendity. Reconnect after declining. Restore and Unlink remain available before requesting deletion. Saved Content packages stay separate.
