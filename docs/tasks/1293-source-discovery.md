# 1293: Include image and texture sources in full builds

- **Status:** integration
- **Authorization:** 1.2.6 Hub, Windows linker failures
- **Requirements:** Link all eight root-level production units in each build system. Keep test and stress group discovery separate.
- **Decisions:** Use distinct Windows object prefixes to avoid matching test stems.
- **Implementation:** Hub
- **PR:** Pending

Verify source discovery and clean builds against the failing win3 baseline. Keep existing owner directories supported.
Regression case: execute root-level file discovery through actual batch, Bash and CMake sections and verify matching paths. Retain nested and ignored file checks.
