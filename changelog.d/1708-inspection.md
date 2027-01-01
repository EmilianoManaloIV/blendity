## 2026-12-31 (round 1708): Check Unity bridge inspection progress before polling

**Fixed** The preview test now reads the progress toast immediately. Advancing a frame first could let a fast inspection publish its final report before the test read the toast.

**Checked** The test requires a pending job, the exact inspection text, a successful preview report and an absent package. Linux job 164374755658 exposed the timing issue. Five consecutive runs passed on each of Windows Full and Linux with real bridge files (38 checks per run).
