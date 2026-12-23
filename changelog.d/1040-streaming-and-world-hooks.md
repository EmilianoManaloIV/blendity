## 2026-12-22 (round 1040): Shared chunk and world requests

**Added** local, opt-in volume hooks for streaming, navigation area, cost and exclusion, and visibility. Groups can preload the same chunk by distance. Each keeps its release delay, and returning before expiry cancels that release. The host receives one unload after the last request expires. Local handlers must provide loading, baking or culling.

**Checked** 43 focused Windows Clang checks with fast math and the live profile resolver. Joined application checks remain with the Hub.
