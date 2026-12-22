# 1001 Exercise a compound exceeding 32 KiB

R-01, ADR 0196. The 640-column test passed geometry and persistence but encoded a record smaller than the intended 32 KiB boundary. Increase the fixture to 1,024 unit-footprint columns and check their summed volume, gaps, persisted count and payload length. Product code is unchanged.
