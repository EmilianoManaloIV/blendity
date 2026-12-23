## 2026-12-22 (round 978): Transfer only explicit collision to linked meshes

**Asked** Keep visual meshes free of implicit collision and simplify shape transfer between engines.

**Changed** Unreal Live Link enables collision for authored shapes and explicit triangle collision. Removing the last generated shape keeps unrelated manual primitives. The sender and named export omit unknown single shapes.

**Verification** Exercise shape changes, removal, reconnect and trigger support on the receiving engine.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets with per-owner channel and trigger settings (round 964).
  [Transfer collision shapes](docs/guides/collider-transfer.md) with Live Link or named mesh exports.
