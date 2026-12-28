# Live Link native suites

Use the assigned paths in expected.txt (the 1.2.5 dispatch inventory). The build scripts discover files directly.
For example, tests/ll125/test_1063.cpp defines one global function.

```cpp
#include "../test_common.h"

void run_ll125_1063_tests() {
  test("Live Link example", [] { CHECK(2 + 2 == 4); });
}
```

Substitute the four-digit task number and real checks. Run `blendity_tests --group ll125_1063`.
Keep native sources directly under src/scene/ll125 or src/editor/ll125 with the ll125_ prefix.
No separate runner edits are needed.

Run `python tools/ll125/build/check.py --partial` during integration.
For qualification, drop --partial and add `--binary PATH_TO_BLENDITY_TESTS` for each clean build.
A missing file, unexpected source such as test_identity.cpp, duplicate group or missing shard fails qualification.
The source check cannot establish linkage or executable behaviour. Run the selected groups too.

Run `python tools/ll125/build/test_discovery.py` with Bash, CMake and Ninja on PATH.
On Windows use Git Bash ahead of the WSL launcher. The fixture exercises cmd.exe on Windows
and Bash and CMake everywhere, without invoking a compiler.
