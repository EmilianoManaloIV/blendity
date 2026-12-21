# 0928: Isolate the paired benchmark test

- **Status:** in review
- **Authorization:** 1.2.2 test failure repairs
- **Requirements:** Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **PR:** #549

## Scope and acceptance

On Linux with Python 3.14 the synthetic CLI test replaces subprocess.run globally. Platform detection calls uname -p and the fixture treats -p as a benchmark route. Restrict the fake runner to the two benchmark modules. Preserve real platform detection, keep the probe synthetic and exercise the existing evidence corruption checks. Verify fresh Python processes on Windows and Linux. Leave production capture unchanged.
