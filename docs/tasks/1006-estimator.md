# 1006 Tune Auto Fit and measure compound collision in Unity

Owner request: outperform hand tuning where possible, validate multiple complex scenes, report Unity compound performance and install the verified build. R-01, Q-03, ADR 0196 and 0204.

Compare unmodified hand-set choices, the previous estimator and revised choices with the same geometry, contacts, speeds and time steps. Keep sensors, disabled and manual choices intact. Measure representative timing and variability separately from correctness. Keep conservative fallback, verify manual restoration, movement, save and reload. Do not describe a regression or measurement noise as a gain.

Hub owns estimator, integration, documentation, timings, package and publication. Unity worker owns isolated Unity tests, scene worker owns new scene builders and probes, review worker owns independent performance audit. Scratch in C:/blab/p123/tune1006. No changes to owner projects. Use fresh archives for installation and verify rollback.
