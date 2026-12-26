## 2026-12-26 (round 1345): Relayed Blender observations

**Asked:** Verify delayed Blender disconnects against independent Live Link evidence.

**Fixed (task 1345)** The visual collector checks relay bytes, stage peers and original Blender engine readbacks before binding a live observation. Use --live ROOT/strict --wire ROOT/wire alongside ROOT/run.

**Checked:** Offline binding checks only. Visual approval and joined qualification remain separate. No editor stress path changed.
