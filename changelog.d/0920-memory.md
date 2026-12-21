## 2026-12-21 (round 920): Account for paint snapshots in surface jobs

**Asked** Explain the memory held by private paint images while a surface updates.

**Changed** The memory report counts the image objects and pixel buffers copied for a
surface job, including nested layers and masks. The count remains until the editor
releases the job. It excludes allocator overhead and images loaded later by the worker.

**Checked** Added a regression for surfaces with and without paint, shared source
images, nested paint and mask copies, and completed jobs waiting for the editor.
All 12 checks passed on Windows and Linux, including a Linux sanitizer run.
