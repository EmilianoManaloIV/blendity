## 2026-12-25 (round 1293): Include image and texture sources in full builds

**Asked:** Resolve missing image and texture code during linking.

**Fixed (task 1293)**
- Windows, shell and CMake builds now discover eight image and codec files directly inside their production folders. Windows uses distinct names for test and production objects.

**Checked:** Audited source locations against six missing Windows symbols. Clean rebuild pending.
All four discovery and include checks passed, including flat image and texture folders in Windows, Bash and CMake.
